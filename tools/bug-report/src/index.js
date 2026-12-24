import { MAX_ANSWER_BYTES, mayAnswer, readAnswer, readIds } from "./answers.js";
import { MAX_BODY_BYTES, Rejected, discordMessage, readReport, threadName } from "./report.js";
export { Answers } from "./answers.js";
export { Limits } from "./limits.js";

const ONLY_FORUMS_HAVE_THREADS = 220003;

async function askLimits(env, question) {
    const limits = env.LIMITS.get(env.LIMITS.idFromName("all"));
    const answer = await limits.fetch("https://limits/", {
        method: "POST",
        body: JSON.stringify({ ...question, now: Date.now() }),
    });
    return answer.json();
}

async function post(env, message, logs) {
    const form = new FormData();
    form.set("payload_json", JSON.stringify(message));
    logs.forEach((log, i) => form.set(`files[${i}]`, new Blob([log.text], { type: "text/plain" }), log.name));
    return fetch(`${env.DISCORD_WEBHOOK}?wait=true`, { method: "POST", body: form });
}

async function deliver(env, report, logs, id) {
    const message = discordMessage(report, id);
    let answer = await post(env, { ...message, thread_name: threadName(report) }, logs);
    if (answer.status === 400 && (await answer.json()).code === ONLY_FORUMS_HAVE_THREADS) {
        answer = await post(env, message, logs);
    }
    return answer.ok;
}

function checkSize(request, most) {
    const size = Number(request.headers.get("content-length"));
    if (!size) throw new Rejected(411, "length_required");
    if (size > most) throw new Rejected(413, "too_large");
}

// The game asks what became of its reports with POST, a developer answers them with PUT.
async function answers(request, env) {
    const answering = request.method === "PUT";
    if (!answering && request.method !== "POST") throw new Rejected(405, "post_only");
    if (answering && !(await mayAnswer(request, env.ANSWER_TOKEN))) throw new Rejected(403, "forbidden");
    checkSize(request, MAX_ANSWER_BYTES);
    let question;
    try {
        question = (await request.json()) ?? {};
    } catch {
        throw new Rejected(400, "invalid_json");
    }
    const ids = readIds(question.ids);
    const answer = answering ? readAnswer(question) : undefined;
    const kept = env.ANSWERS.get(env.ANSWERS.idFromName("all"));
    const found = await kept.fetch("https://answers/", { method: "POST", body: JSON.stringify({ ids, answer }) });
    return Response.json(answering ? {} : { answers: await found.json() });
}

async function accept(request, env) {
    if (request.method !== "POST") throw new Rejected(405, "post_only");
    checkSize(request, MAX_BODY_BYTES);
    const address = request.headers.get("cf-connecting-ip");
    if (!address) throw new Rejected(400, "no_address");
    let form;
    try {
        form = await request.formData();
    } catch {
        throw new Rejected(400, "invalid_report");
    }
    const { report, logs } = await readReport(form);

    const { id, refused } = await askLimits(env, { address, text: report.title + "\n" + report.description });
    if (refused) throw new Rejected(refused === "duplicate" ? 409 : 429, refused);

    let delivered = false;
    try {
        delivered = await deliver(env, report, logs, id);
    } finally {
        if (!delivered) await askLimits(env, { release: id });
    }
    if (!delivered) throw new Rejected(502, "not_delivered");
    return Response.json({ id }, { status: 201 });
}

async function route(request, env) {
    const { pathname } = new URL(request.url);
    if (pathname === "/report") return accept(request, env);
    if (pathname === "/answers") return answers(request, env);
    throw new Rejected(404, "not_found");
}

export default {
    async fetch(request, env) {
        const cors = {
            "access-control-allow-origin": env.WEB_ORIGIN,
            "access-control-allow-methods": "POST",
            "access-control-allow-headers": "content-type",
            vary: "origin",
        };
        if (request.method === "OPTIONS") return new Response(null, { status: 204, headers: cors });
        let response;
        try {
            response = await route(request, env);
        } catch (error) {
            const known = error instanceof Rejected;
            response = Response.json({ error: known ? error.message : "failed" }, { status: known ? error.status : 500 });
        }
        for (const [name, value] of Object.entries(cors)) response.headers.set(name, value);
        return response;
    },
};
