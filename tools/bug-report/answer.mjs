#!/usr/bin/env node
// Tells the players who sent a report what became of it. See README.md.
import { execFileSync } from "node:child_process";
import { fileURLToPath } from "node:url";
import { parseArgs } from "node:util";

const FILE = "repos/theperlinproject/perlin/contents/answers.json";
const BRANCH = "report-answers";
const STATES = { working: "working", "needs-info": "needs_info", fixed: "fixed", "not-a-bug": "not_a_bug" };
const USAGE = `answer.mjs show <report>...
answer.mjs working|needs-info|not-a-bug|clear <report>... [--note "for the player"]
answer.mjs fixed <report>... --commit <commit on main> [--note "for the player"]`;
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
    if (!given.length || !(["show", "clear"].includes(verb) || Object.hasOwn(STATES, verb))) throw new Error(USAGE);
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

function run(tool, args, input) {
    return execFileSync(tool, args, { encoding: "utf8", input, stdio: ["pipe", "pipe", "pipe"] });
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

function main() {
    const command = readCommand(process.argv.slice(2));
    const file = JSON.parse(run("gh", ["api", `${FILE}?ref=${BRANCH}`]));
    let answers = JSON.parse(Buffer.from(file.content, "base64").toString("utf8"));
    if (command.verb !== "show") {
        if (command.commit) command.build = buildOf(command.commit);
        answers = withAnswer(answers, command, new Date().toISOString().slice(0, 10));
        const content = Buffer.from(JSON.stringify(answers, null, 1) + "\n").toString("base64");
        // GitHub refuses the file when somebody else answered since it was read.
        const change = { branch: BRANCH, sha: file.sha, message: `${command.verb} ${command.ids.join(" ")}`, content };
        run("gh", ["api", "--method", "PUT", FILE, "--input", "-"], JSON.stringify(change));
    }
    for (const id of command.ids) {
        const { state = "no answer", build, note } = answers[id] ?? {};
        console.log([id, state, build && `in build ${build}`, note].filter(Boolean).join("  "));
    }
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
    try {
        main();
    } catch (error) {
        console.error(error.stderr || error.message);
        process.exitCode = 1;
    }
}
