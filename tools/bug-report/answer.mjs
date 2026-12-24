#!/usr/bin/env node
// Tells the players who sent a report what became of it. See README.md.
import { execFileSync } from "node:child_process";
import { readFileSync } from "node:fs";
import { homedir } from "node:os";
import { join } from "node:path";
import { fileURLToPath } from "node:url";
import { parseArgs } from "node:util";

const SERVER = "https://perlin-reports.pages.dev/answers";
const STATES = { working: "working", "needs-info": "needs_info", fixed: "fixed", "not-a-bug": "not_a_bug", clear: "none" };
const USAGE = `answer.mjs show <report>...
answer.mjs working|needs-info|not-a-bug|clear <report>... [--note "for the player"]
answer.mjs fixed <report>... --commit <commit on main> [--note "for the player"]`;

// The first build whose commit holds the fix. Each push to main builds under a higher number.
export function firstBuildWith(builds, contains) {
    const numbers = builds.filter((build) => contains(build.headSha)).map((build) => build.number);
    return numbers.length ? Math.min(...numbers) : 0;
}

export function readCommand(args) {
    const { values, positionals } = parseArgs({
        args,
        allowPositionals: true,
        options: { commit: { type: "string" }, note: { type: "string" } },
    });
    const [verb, ...ids] = positionals;
    if (!ids.length || (verb !== "show" && !Object.hasOwn(STATES, verb))) throw new Error(USAGE);
    if ((verb === "fixed") !== (values.commit !== undefined)) throw new Error("--commit goes with fixed, and only there");
    if (values.commit !== undefined && !/^[0-9a-f]{7,40}$/.test(values.commit)) throw new Error("--commit takes the hash of a commit");
    return { verb, ids: ids.map((id) => id.toUpperCase()), ...values };
}

function buildOf(commit) {
    const run = (tool, ...args) => execFileSync(tool, args, { encoding: "utf8", stdio: ["ignore", "pipe", "pipe"] });
    run("git", "fetch", "--quiet", "origin", "main");
    const builds = JSON.parse(run("gh", "run", "list", "--workflow", "Build", "--branch", "main", "--limit", "100", "--json", "number,headSha"));
    const build = firstBuildWith(builds, (head) => {
        try {
            run("git", "merge-base", "--is-ancestor", commit, head);
            return true;
        } catch {
            return false;
        }
    });
    if (!build) throw new Error(`no build of main holds ${commit} yet`);
    return build;
}

async function ask(method, question, headers = {}) {
    const response = await fetch(SERVER, { method, body: JSON.stringify(question), headers: { "content-type": "application/json", ...headers } });
    const answer = await response.json();
    if (!response.ok) throw new Error(`the server said ${answer.error}`);
    return answer;
}

async function main() {
    const { verb, ids, commit, note } = readCommand(process.argv.slice(2));
    if (verb !== "show") {
        const token = process.env.PERLIN_REPORTS_TOKEN ?? readFileSync(join(homedir(), ".config/perlin-reports/token"), "utf8").trim();
        const answer = { ids, state: STATES[verb], note, build: commit && buildOf(commit) };
        await ask("PUT", answer, { authorization: `Bearer ${token}` });
    }
    const { answers } = await ask("POST", { ids });
    for (const id of ids) {
        const { state = "no answer", build, note: text } = answers[id] ?? {};
        console.log([id, state, build && `in build ${build}`, text].filter(Boolean).join("  "));
    }
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
    main().catch((error) => {
        console.error(error.message);
        process.exitCode = 1;
    });
}
