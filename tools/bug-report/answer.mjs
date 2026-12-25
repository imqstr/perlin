#!/usr/bin/env node
// Tells the players who sent a report what became of it. See README.md.
import { execFileSync } from "node:child_process";
import { cpSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { setTimeout as sleep } from "node:timers/promises";
import { fileURLToPath } from "node:url";
import { parseArgs } from "node:util";

const PROJECT = "perlin-reports";
const SITE = fileURLToPath(new URL("address", import.meta.url));
const STATES = { working: "working", "needs-info": "needs_info", fixed: "fixed", "not-a-bug": "not_a_bug" };
const USAGE = `answer.mjs show <report>...
answer.mjs working|needs-info|not-a-bug|clear <report>... [--note "for the player"]
answer.mjs fixed <report>... --commit <commit on main> [--note "for the player"]
answer.mjs publish`;
const ID = /^(?:[0-9A-F]{6}|[0-9A-HJKMNP-TV-Z]{8})$/; // the first reports have six digits
const MAX_NOTE = 200;
const KEPT_DAYS = 365;

export function readCommand(args) {
    const { values, positionals } = parseArgs({
        args,
        allowPositionals: true,
        options: { commit: { type: "string" }, note: { type: "string" } },
    });
    const [verb, ...given] = positionals;
    if (!(["show", "clear", "publish"].includes(verb) || Object.hasOwn(STATES, verb))) throw new Error(USAGE);
    if ((verb === "publish") !== !given.length) throw new Error(USAGE);
    if ((verb === "fixed") !== (values.commit !== undefined)) throw new Error("--commit goes with fixed, and only there");
    if (values.commit !== undefined && !/^[0-9a-f]{7,40}$/.test(values.commit)) throw new Error("--commit takes the hash of a commit");
    const ids = given.map((id) => id.toUpperCase());
    for (const id of ids) if (!ID.test(id)) throw new Error(`${id} is not the number of a report`);
    const note = values.note?.replace(/[\p{Cc}\p{Cf}\s]+/gu, " ").trim();
    if (note?.length > MAX_NOTE) throw new Error(`a note has at most ${MAX_NOTE} characters`);
    return { verb, ids, commit: values.commit, note };
}

// The first build whose commit holds the fix. Each push to main builds under a higher number.
export function firstBuildWith(builds, contains) {
    const numbers = builds.filter((build) => contains(build.headSha)).map((build) => build.number);
    return numbers.length ? Math.min(...numbers) : 0;
}

export function withAnswer(answers, { verb, ids, note, build }, today) {
    const oldest = new Date(Date.parse(today) - KEPT_DAYS * 24 * 60 * 60 * 1000).toISOString().slice(0, 10);
    const kept = Object.entries(answers).filter(([id, answer]) => !ids.includes(id) && answer.at >= oldest);
    const answer = { state: STATES[verb], ...(build && { build }), ...(note && { note }), at: today };
    const added = verb === "clear" ? [] : ids.map((id) => [id, answer]);
    return Object.fromEntries([...kept, ...added].sort(([a], [b]) => (a < b ? -1 : 1)));
}

function run(tool, args, cwd) {
    return execFileSync(tool, args, { cwd, encoding: "utf8", stdio: ["ignore", "pipe", "pipe"] });
}

function buildOf(commit) {
    run("git", ["fetch", "--quiet", "origin", "main"]);
    const list = ["run", "list", "--workflow", "Build", "--branch", "main", "--event", "push", "--limit", "100"];
    const builds = JSON.parse(run("gh", [...list, "--json", "number,headSha"]));
    const build = firstBuildWith(builds, (head) => {
        try {
            run("git", ["merge-base", "--is-ancestor", commit, head]);
            return true;
        } catch {
            return false;
        }
    });
    if (!build) throw new Error(`no build of main holds ${commit} yet`);
    return build;
}

// The public address can show an older file for a while, the address of one deployment always has its own.
async function download() {
    const list = ["pages", "deployment", "list", "--project-name", PROJECT, "--environment", "production", "--json"];
    const [latest] = JSON.parse(run("npx", ["wrangler", ...list]));
    const file = `${latest.Deployment}/answers.json`;
    for (let attempt = 1; ; ++attempt) {
        const response = await fetch(file).catch((error) => ({ status: error.message }));
        if (response.ok) return response.json();
        if (attempt === 10) throw new Error(`${file} answered ${response.status}`);
        await sleep(2000);
    }
}

// A deployment replaces the whole site, so the answers always go up together with the rest of it.
function deploy(answers) {
    const folder = mkdtempSync(join(tmpdir(), "perlin-answers-"));
    try {
        cpSync(SITE, folder, { recursive: true });
        writeFileSync(join(folder, "public", "answers.json"), JSON.stringify(answers, null, 1) + "\n");
        run("npx", ["wrangler", "pages", "deploy", "--branch", "main", "--commit-dirty=true"], folder);
    } finally {
        rmSync(folder, { recursive: true });
    }
}

async function main() {
    const command = readCommand(process.argv.slice(2));
    let answers = await download();
    if (command.verb !== "show") {
        if (command.commit) command.build = buildOf(command.commit);
        if (command.verb !== "publish") answers = withAnswer(answers, command, new Date().toISOString().slice(0, 10));
        deploy(answers);
    }
    for (const id of command.ids) {
        const { state = "no answer", build, note } = answers[id] ?? {};
        console.log([id, state, build && `in build ${build}`, note].filter(Boolean).join("  "));
    }
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
    main().catch((error) => {
        console.error(error.stderr || error.message);
        process.exitCode = 1;
    });
}
