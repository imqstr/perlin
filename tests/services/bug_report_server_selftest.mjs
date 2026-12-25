import assert from "node:assert/strict";
import { beforeEach, test } from "node:test";
import { firstBuildWith, readCommand, withAnswer } from "../../tools/bug-report/answer.mjs";
import worker, { Limits } from "../../tools/bug-report/src/index.js";
import { networksOf } from "../../tools/bug-report/src/limits.js";

const REPORT = { title: "Boat sinks", description: "It sinks on ice.", version: "1.0.1860", game: "Bedrock 1.26.70" };

const HOUR = 60 * 60 * 1000;
const DAY = 24 * HOUR;

let env, sent, deleted, stored, limits, forum, discordStatus, flooding;

beforeEach(() => {
    stored = new Map();
    let alarm = null;
    const storage = {
        get: async (key) => stored.get(key),
        put: async (key, value) => void stored.set(key, value),
        delete: async (key) => stored.delete(key),
        list: async ({ prefix }) => new Map([...stored].filter(([key]) => key.startsWith(prefix))),
        getAlarm: async () => alarm,
        setAlarm: async (time) => void (alarm = time),
    };
    env = {
        WEB_ORIGIN: "https://theperlinproject.github.io",
        PER_HOUR: 3,
        PER_DAY: 10,
        NEAR_PER_HOUR: 10,
        NEAR_PER_DAY: 30,
        TOTAL_PER_HOUR: 40,
        TOTAL_PER_DAY: 200,
        KEPT_DAYS: 90,
        DISCORD_WEBHOOK: "https://discord.test/hook",
    };
    let last = Promise.resolve();
    const blockConcurrencyWhile = (work) => (last = last.then(work));
    limits = new Limits({ storage, blockConcurrencyWhile }, env);
    limits.runAlarm = async () => {
        if (alarm === null || Date.now() < alarm) return;
        alarm = null;
        await limits.alarm();
    };
    limits.alarmIsSet = () => alarm !== null;
    env.LIMITS = { idFromName: (name) => name, get: () => ({ fetch: (url, init) => limits.fetch(new Request(url, init)) }) };
    flooding = false;
    env.FLOOD = { limit: async () => ({ success: !flooding }) };
    sent = [];
    deleted = [];
    forum = true;
    discordStatus = 200;
    globalThis.fetch = async (url, init) => {
        if (init.method === "DELETE") {
            if (discordStatus === 200) deleted.push(url);
            return new Response(null, { status: discordStatus === 200 ? 204 : discordStatus });
        }
        const message = JSON.parse(init.body.get("payload_json"));
        if (message.thread_name && !forum) return Response.json({ code: 220003 }, { status: 400 });
        const files = await Promise.all(["files[0]", "files[1]"].map((name) => init.body.get(name)).filter(Boolean)
            .map(async (file) => [file.name, await file.text()]));
        if (discordStatus === 200) sent.push({ url, message, files });
        return Response.json({ id: `m${sent.length}`, channel_id: "c1" }, { status: discordStatus });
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
async function forget(id, key) {
    const body = JSON.stringify({ id, key });
    const headers = { "content-length": String(body.length), "cf-connecting-ip": "203.0.113.7" };
    const response = await worker.fetch(new Request("https://reports.test/report", { method: "DELETE", body, headers }), env);
    return { status: response.status, ...(await response.json()) };
}
async function at(time, work) {
    const now = Date.now;
    Date.now = () => time;
    try {
        return await work();
    } finally {
        Date.now = now;
    }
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

test("an address cannot change its network", async () => {
    for (let i = 1; i <= 3; i++) assert.equal((await send(numbered(i), { address: `2001:db8:1:2::${i}` })).status, 201);
    assert.equal((await send(numbered(4), { address: "2001:0DB8:0001:0002:ffff:1:2:3" })).error, "too_many");
    assert.equal((await send(numbered(5), { address: "2001:db8:1:3::1" })).status, 201);
});

test("a neighbourhood has its own limit", async () => {
    env.NEAR_PER_HOUR = 4;
    for (let i = 1; i <= 4; i++) assert.equal((await send(numbered(i), { address: `2001:db8:1:${i}::1` })).status, 201);
    assert.equal((await send(numbered(5), { address: "2001:db8:1:5::1" })).error, "too_many");
    assert.equal((await send(numbered(6), { address: "2001:db8:2:5::1" })).status, 201);
    for (let i = 1; i <= 4; i++) assert.equal((await send(numbered(10 + i), { address: `203.0.113.${i}` })).status, 201);
    assert.equal((await send(numbered(15), { address: "203.0.113.5" })).error, "too_many");
});

test("a flood leaves room for the rest of the day", async () => {
    env.TOTAL_PER_HOUR = 2;
    for (const address of ["192.0.2.1", "198.51.100.1"]) assert.equal((await send(numbered(address), { address })).status, 201);
    assert.equal((await send(numbered(3), { address: "203.0.113.1" })).error, "busy");
    const later = await at(Date.now() + 61 * 60 * 1000, () => send(numbered(4), { address: "203.0.113.1" }));
    assert.equal(later.status, 201);
});

test("a flood is stopped before it is read or counted", async () => {
    flooding = true;
    env.LIMITS = { idFromName: () => assert.fail("counted") };
    assert.deepEqual([429, "too_many"], [(await send("not json")).status, (await send("not json")).error]);
    assert.equal(sent.length, 0);
});

test("a player can delete a report, and nobody else can", async () => {
    const { id, key } = await send();
    assert.match(key, /^[0-9a-f]{32}$/);
    assert.ok(!JSON.stringify([...stored]).includes(key));
    assert.deepEqual([403, "wrong_key"], [(await forget(id, "0".repeat(32))).status, (await forget(id, "")).error]);
    assert.deepEqual(deleted, []);
    discordStatus = 500;
    assert.deepEqual([502, "not_deleted"], [(await forget(id, key)).status, (await forget(id, key)).error]);
    discordStatus = 200;
    assert.equal((await forget(id, key)).status, 200);
    assert.deepEqual(deleted, ["https://discord.test/hook/messages/m1?thread_id=c1"]);
    assert.equal((await forget(id, key)).status, 200);
    assert.equal(deleted.length, 1);
    for (const wrong of [["../..", key], [5, key], [id, 5], [undefined, key]]) assert.equal((await forget(...wrong)).status, 400);
});

test("a message in a text channel is deleted without a thread", async () => {
    forum = false;
    const { id, key } = await send();
    await forget(id, key);
    assert.deepEqual(deleted, ["https://discord.test/hook/messages/m1"]);
});

test("nothing is kept for longer than the privacy page says", async () => {
    const start = Date.now();
    await send();
    assert.ok(JSON.stringify(stored.get("reports")).includes("who"));
    await at(start + DAY + HOUR, () => limits.runAlarm());
    assert.deepEqual(stored.get("reports"), []);
    await at(start + 89 * DAY, () => limits.runAlarm());
    assert.deepEqual(deleted, []);
    discordStatus = 500;
    await at(start + 90 * DAY + HOUR, () => limits.runAlarm());
    discordStatus = 200;
    await at(start + 90 * DAY + 3 * HOUR, () => limits.runAlarm());
    assert.equal(deleted.length, 1);
    assert.ok(![...stored.keys()].some((name) => name.startsWith("message:")));
    assert.ok(!limits.alarmIsSet());
});

test("networks of all kinds of addresses", () => {
    const networks = (address) => Object.values(networksOf(address));
    assert.deepEqual(networks("203.0.113.7"), ["203.0.113.7", "203.0.113"]);
    assert.deepEqual(networks("2001:db8::1"), ["2001:db8:0:0", "2001:db8:0"]);
    assert.deepEqual(networks("2001:0db8:00a0:0000:1:2:3:4"), ["2001:db8:a0:0", "2001:db8:a0"]);
    assert.deepEqual(networks("::1"), ["0:0:0:0", "0:0:0"]);
    assert.deepEqual(networks("fe80::"), ["fe80:0:0:0", "fe80:0:0"]);
});

test("the command finds the first build with a fix", () => {
    const builds = [{ number: 12, headSha: "c" }, { number: 11, headSha: "b" }, { number: 10, headSha: "a" }];
    assert.equal(firstBuildWith(builds, (head) => head !== "a"), 11);
    assert.equal(firstBuildWith(builds, () => false), 0);
});

test("the command knows its words", () => {
    assert.deepEqual(readCommand(["fixed", "7k3qf2ab", "ABCDEF", "--commit", "797b670"]), { verb: "fixed", ids: ["7K3QF2AB", "ABCDEF"], commit: "797b670", note: undefined });
    assert.deepEqual(readCommand(["needs-info", "ABCDEF", "--note", " Which\u202e\n server? "]), { verb: "needs-info", ids: ["ABCDEF"], commit: undefined, note: "Which server?" });
    assert.deepEqual(readCommand(["publish"]), { verb: "publish", ids: [], commit: undefined, note: undefined });
    for (const wrong of [[], ["fixed"], ["show"], ["publish", "ABCDEF"], ["done", "ABCDEF"], ["fixed", "ABCDEF"], ["working", "ABCDEF", "--commit", "797b670"], ["fixed", "ABCDEF", "--commit", "--all"], ["toString", "ABCDEF"], ["working", "../../x"], ["working", "ABCDEF", "--note", "x".repeat(201)]]) {
        assert.throws(() => readCommand(wrong));
    }
});

test("an answer replaces the old one and old answers go", () => {
    const before = { AAAAAA: { state: "working", at: "2026-12-01" }, BBBBBB: { state: "fixed", build: 7, at: "2025-12-24" }, CCCCCC: { state: "fixed", at: "2025-12-26" } };
    const after = withAnswer(before, { verb: "fixed", ids: ["DDDDDDDD", "AAAAAA"], build: 9, note: "Done." }, "2026-12-25");
    const answer = { state: "fixed", build: 9, note: "Done.", at: "2026-12-25" };
    assert.deepEqual(after, { AAAAAA: answer, CCCCCC: before.CCCCCC, DDDDDDDD: answer });
    assert.deepEqual(Object.keys(withAnswer(after, { verb: "clear", ids: ["AAAAAA", "CCCCCC"] }, "2026-12-25")), ["DDDDDDDD"]);
});
