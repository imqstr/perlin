import { MAX_BODY_BYTES, Rejected, discordMessage, readReport, threadName } from "./report.js";
import { networksOf } from "./limits.js";
export { Limits } from "./limits.js";

const ONLY_FORUMS_HAVE_THREADS = 220003;
const ID = /^[0-9A-HJKMNP-TV-Z]{8}$/;

async function askLimits(env, action, question) {
    const limits = env.LIMITS.get(env.LIMITS.idFromName("all"));
    const answer = await limits.fetch("https://limits/", {
        method: "POST",
        body: JSON.stringify({ action, ...question, now: Date.now() }),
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
    let forum = true;
    let answer = await post(env, { ...message, thread_name: threadName(report) }, logs);
    if (answer.status === 400 && (await answer.json()).code === ONLY_FORUMS_HAVE_THREADS) {
        forum = false;
        answer = await post(env, message, logs);
    }
    if (!answer.ok) return null;
    const posted = await answer.json();
    return { message: posted.id, thread: forum ? posted.channel_id : undefined };
}

async function accept(request, env) {
    if (new URL(request.url).pathname !== "/report") throw new Rejected(404, "not_found");
    if (!["POST", "DELETE"].includes(request.method)) throw new Rejected(405, "post_only");
    const size = Number(request.headers.get("content-length"));
    if (!size) throw new Rejected(411, "length_required");
    if (size > MAX_BODY_BYTES) throw new Rejected(413, "too_large");
    const address = request.headers.get("cf-connecting-ip");
    if (!address) throw new Rejected(400, "no_address");
    const { success } = await env.FLOOD.limit({ key: networksOf(address).own });
    if (!success) throw new Rejected(429, "too_many");
    return request.method === "DELETE" ? forget(request, env) : take(request, env, address);
}

async function forget(request, env) {
    const { id, key } = await request.json().catch(() => ({}));
    if (typeof id !== "string" || typeof key !== "string" || !ID.test(id)) throw new Rejected(400, "invalid_report");
    const { refused } = await askLimits(env, "forget", { id, key });
    if (refused) throw new Rejected(refused === "wrong_key" ? 403 : 502, refused);
    return Response.json({});
}

async function take(request, env, address) {
    let form;
    try {
        form = await request.formData();
    } catch {
        throw new Rejected(400, "invalid_report");
    }
    const { report, logs } = await readReport(form);

    const { id, refused } = await askLimits(env, "count", { address, text: report.title + "\n" + report.description });
    if (refused) throw new Rejected(refused === "duplicate" ? 409 : 429, refused);

    let delivered = null;
    try {
        delivered = await deliver(env, report, logs, id);
    } finally {
        if (!delivered) await askLimits(env, "count", { release: id });
    }
    if (!delivered) throw new Rejected(502, "not_delivered");
    const { key } = await askLimits(env, "sent", { id, ...delivered });
    return Response.json({ id, key }, { status: 201 });
}

export default {
    async fetch(request, env) {
        const cors = {
            "access-control-allow-origin": env.WEB_ORIGIN,
            "access-control-allow-methods": "POST, DELETE",
            "access-control-allow-headers": "content-type",
            vary: "origin",
        };
        if (request.method === "OPTIONS") return new Response(null, { status: 204, headers: cors });
        let response;
        try {
            response = await accept(request, env);
        } catch (error) {
            const known = error instanceof Rejected;
            response = Response.json({ error: known ? error.message : "failed" }, { status: known ? error.status : 500 });
        }
        for (const [name, value] of Object.entries(cors)) response.headers.set(name, value);
        return response;
    },
};
