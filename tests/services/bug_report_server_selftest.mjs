import assert from "node:assert/strict";
import { beforeEach, test } from "node:test";
import { firstBuildWith, readCommand } from "../../tools/bug-report/answer.mjs";
import worker, { Answers, Limits } from "../../tools/bug-report/src/index.js";

const REPORT = { title: "Boat sinks", description: "It sinks on ice.", version: "1.0.1860", game: "Bedrock 1.26.70" };

let env, sent, forum, discordStatus;

beforeEach(() => {
    const stored = new Map();
    const storage = { get: async (key) => stored.get(key), put: async (key, value) => void stored.set(key, value) };
    env = {
        WEB_ORIGIN: "https://theperlinproject.github.io",
        PER_HOUR: 3,
        PER_DAY: 10,
        TOTAL_PER_DAY: 200,
        DISCORD_WEBHOOK: "https://discord.test/hook",
    };
    let last = Promise.resolve();
    const blockConcurrencyWhile = (work) => (last = last.then(work));
    const limits = new Limits({ storage, blockConcurrencyWhile }, env);
    const reach = (object) => ({ idFromName: (name) => name, get: () => ({ fetch: (url, init) => object.fetch(new Request(url, init)) }) });
    env.LIMITS = reach(limits);
    const kept = new Map();
    env.ANSWERS = reach(new Answers({
        storage: {
            get: async (key) => kept.get(key),
            put: async (key, value) => void kept.set(key, value),
            delete: async (key) => kept.delete(key),
        },
    }));
    env.ANSWER_TOKEN = "secret";
    sent = [];
    forum = true;
    discordStatus = 200;
    globalThis.fetch = async (url, init) => {
        const message = JSON.parse(init.body.get("payload_json"));
        if (message.thread_name && !forum) return Response.json({ code: 220003 }, { status: 400 });
        const files = await Promise.all(["files[0]", "files[1]"].map((name) => init.body.get(name)).filter(Boolean)
            .map(async (file) => [file.name, await file.text()]));
        if (discordStatus === 200) sent.push({ url, message, files });
        return Response.json({}, { status: discordStatus });
    };
});

async function send(report = REPORT, { address = "203.0.113.7", logs = {}, ...init } = {}) {
    const form = new FormData();
    form.set("report", typeof report === "string" ? report : JSON.stringify(report));
    for (const [name, text] of Object.entries(logs)) form.set(name, new Blob([text]), name);
    const packed = new Response(form);
    const body = new Uint8Array(await packed.arrayBuffer());
    const request = new Request("https://reports.test/report", {
        method: "POST",
        body,
        headers: {
            "content-type": packed.headers.get("content-type"),
            "content-length": String(body.length),
            "cf-connecting-ip": address,
        },
        ...init,
    });
    const response = await worker.fetch(request, env);
    return { status: response.status, headers: response.headers, ...(await response.json()) };
}
const numbered = (i) => ({ ...REPORT, title: `Bug ${i}` });

test("a report reaches the forum with its logs", async () => {
    const answer = await send(REPORT, { logs: { log: "now", previousLog: "before" } });
    assert.equal(answer.status, 201);
    assert.match(answer.id, /^[0-9A-HJKMNP-TV-Z]{8}$/);
    assert.equal(sent.length, 1);
    assert.equal(sent[0].message.thread_name, "Bug: Boat sinks");
    assert.equal(sent[0].message.embeds[0].footer.text, answer.id);
    assert.deepEqual(sent[0].files, [["perlin.log", "now"], ["perlin.prev.log", "before"]]);
});

test("a text channel gets a message without a thread", async () => {
    forum = false;
    assert.equal((await send()).status, 201);
    assert.equal(sent[0].message.thread_name, undefined);
});

test("ideas and crashes are easy to tell from bugs", async () => {
    await send({ ...REPORT, kind: "idea" }, { address: "a" });
    await send({ ...REPORT, kind: "crash", title: "SIGSEGV" }, { address: "b" });
    assert.deepEqual(sent.map(({ message }) => message.thread_name), ["Idea: Boat sinks", "Crash: SIGSEGV"]);
});

test("text cannot mention anybody or hide a link", async () => {
    await send({ ...REPORT, title: "@everyone", description: "[free](https://bad.test) <@123> ```" });
    const [{ message }] = sent;
    assert.deepEqual(message.allowed_mentions, { parse: [] });
    assert.equal(message.embeds[0].title, "Bug: \\@everyone");
    assert.equal(message.embeds[0].description, "\\[free\\]\\(https://bad.test\\) \\<\\@123\\> \\`\\`\\`");
});

test("bad reports are refused", async () => {
    const refusals = [
        ["not json", "invalid_report"],
        [{ ...REPORT, title: " " }, "missing_title"],
        [{ ...REPORT, title: "x".repeat(101) }, "too_long_title"],
        [{ ...REPORT, description: 5 }, "invalid_description"],
        [{ ...REPORT, kind: "spam" }, "invalid_kind"],
        [{ ...REPORT, server: "play.example.net" }, "unknown_field"],
    ];
    for (const [report, error] of refusals) assert.deepEqual([400, error], [(await send(report)).status, (await send(report)).error]);
    assert.equal((await send(REPORT, { logs: { log: "x".repeat(1024 * 1024 + 1) } })).error, "log_too_large");
    assert.equal((await send(REPORT, { logs: { log: "x".repeat(3 * 1024 * 1024) } })).error, "too_large");
    assert.equal(sent.length, 0);
});

test("other requests are refused", async () => {
    const ask = async (path, method) => (await worker.fetch(new Request("https://reports.test" + path, { method }), env)).status;
    assert.equal(await ask("/report", "GET"), 405);
    assert.equal(await ask("/", "POST"), 404);
    assert.equal(await ask("/report", "OPTIONS"), 204);
});

test("one address may send three reports an hour", async () => {
    const answers = await Promise.all([1, 2, 3].map((i) => send(numbered(i))));
    assert.ok(answers.every((answer) => answer.status === 201));
    assert.deepEqual([429, "too_many"], [(await send(numbered(4))).status, (await send(numbered(5))).error]);
    assert.equal((await send(numbered(6), { address: "203.0.113.8" })).status, 201);
});

test("the day has a limit for everybody", async () => {
    env.TOTAL_PER_DAY = 2;
    await send(numbered(1), { address: "a" });
    await send(numbered(2), { address: "b" });
    assert.equal((await send(numbered(3), { address: "c" })).error, "busy");
});

test("the same text is sent once", async () => {
    await send();
    assert.deepEqual([409, "duplicate"], [(await send(REPORT, { address: "b" })).status, (await send()).error]);
});

test("a report that Discord refused can be sent again", async () => {
    discordStatus = 500;
    assert.deepEqual([502, "not_delivered"], [(await send()).status, (await send()).error]);
    discordStatus = 200;
    assert.equal((await send()).status, 201);
});

test("answers never show the webhook", async () => {
    globalThis.fetch = async () => {
        throw new Error("cannot reach " + env.DISCORD_WEBHOOK);
    };
    const answer = await send();
    assert.deepEqual([500, "failed"], [answer.status, answer.error]);
});

async function askAnswers(question, { method = "POST", token } = {}) {
    const body = typeof question === "string" ? question : JSON.stringify(question);
    const headers = { "content-type": "application/json", "content-length": String(body.length) };
    if (token) headers.authorization = `Bearer ${token}`;
    const response = await worker.fetch(new Request("https://reports.test/answers", { method, body, headers }), env);
    return { status: response.status, ...(await response.json()) };
}
const answer = (question, token = "secret") => askAnswers(question, { method: "PUT", token });

test("a player learns what became of a report", async () => {
    const { id } = await send();
    assert.deepEqual(await askAnswers({ ids: [id] }), { status: 200, answers: {} });
    assert.equal((await answer({ ids: [id], state: "fixed", build: 2101, note: " It floats\nnow. " })).status, 200);
    assert.deepEqual((await askAnswers({ ids: [id, "ABCDEF"] })).answers, { [id]: { state: "fixed", build: 2101, note: "It floats now." } });
    await answer({ ids: [id], state: "working", build: 2101 });
    assert.deepEqual((await askAnswers({ ids: [id] })).answers, { [id]: { state: "working" } });
    await answer({ ids: [id], state: "none" });
    assert.deepEqual((await askAnswers({ ids: [id] })).answers, {});
});

test("one answer goes to everybody who reported the same", async () => {
    await answer({ ids: ["AAAAAA", "BBBBBB"], state: "not_a_bug" });
    assert.deepEqual(Object.keys((await askAnswers({ ids: ["AAAAAA", "BBBBBB", "CCCCCC"] })).answers), ["AAAAAA", "BBBBBB"]);
});

test("a note is plain text on one line", async () => {
    await answer({ ids: ["AAAAAA"], state: "needs_info", note: "a\u202eb\u0007 \r\n c" });
    assert.equal((await askAnswers({ ids: ["AAAAAA"] })).answers.AAAAAA.note, "a b c");
});

test("a website cannot answer", async () => {
    const response = await worker.fetch(new Request("https://reports.test/answers", { method: "OPTIONS" }), env);
    assert.equal(response.headers.get("access-control-allow-methods"), "POST");
});

test("only developers answer", async () => {
    const question = { ids: ["AAAAAA"], state: "fixed" };
    for (const token of [undefined, "", "wrong", "secrets"]) assert.equal((await askAnswers(question, { method: "PUT", token })).status, 403);
    delete env.ANSWER_TOKEN;
    assert.equal((await answer(question, "undefined")).status, 403);
    assert.deepEqual((await askAnswers({ ids: ["AAAAAA"] })).answers, {});
});

test("bad questions and answers are refused", async () => {
    const many = Array.from({ length: 51 }, (_, i) => i.toString(16).toUpperCase().padStart(6, "0"));
    for (const ids of [undefined, "AAAAAA", [], ["aaaaaa"], ["AAAAAAA"], ["AAAAAAAI"], ["../AAA"], ["__proto__"], [5], many]) assert.equal((await askAnswers({ ids })).error, "invalid_ids");
    assert.equal((await askAnswers("no json")).error, "invalid_json");
    assert.equal((await askAnswers("null")).error, "invalid_ids");
    assert.equal((await askAnswers({ ids: ["AAAAAA"], more: "x".repeat(5000) })).error, "too_large");
    const refusals = [
        [{ state: "done" }, "invalid_state"],
        [{ state: "fixed", build: -1 }, "invalid_build"],
        [{ state: "fixed", build: "7" }, "invalid_build"],
        [{ state: "fixed", note: "x".repeat(201) }, "too_long_note"],
    ];
    for (const [wrong, error] of refusals) assert.equal((await answer({ ids: ["AAAAAA"], ...wrong })).error, error);
});

test("the command finds the first build with a fix", () => {
    const builds = [{ number: 12, headSha: "c" }, { number: 11, headSha: "b" }, { number: 10, headSha: "a" }];
    assert.equal(firstBuildWith(builds, (head) => head !== "a"), 11);
    assert.equal(firstBuildWith(builds, () => false), 0);
});

test("the command knows its words", () => {
    assert.deepEqual(readCommand(["fixed", "7k3qf2", "ABCDEF", "--commit", "797b670"]), { verb: "fixed", ids: ["7K3QF2", "ABCDEF"], commit: "797b670" });
    assert.deepEqual(readCommand(["needs-info", "ABCDEF", "--note", "Which server?"]), { verb: "needs-info", ids: ["ABCDEF"], note: "Which server?" });
    for (const wrong of [[], ["fixed"], ["done", "ABCDEF"], ["fixed", "ABCDEF"], ["working", "ABCDEF", "--commit", "797b670"], ["fixed", "ABCDEF", "--commit", "--all"], ["toString", "ABCDEF"]]) {
        assert.throws(() => readCommand(wrong));
    }
});
