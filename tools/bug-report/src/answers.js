import { Rejected, clean } from "./report.js";

const STATES = ["working", "needs_info", "fixed", "not_a_bug"];
const MAX_IDS = 50;
const MAX_NOTE = 200;
const MAX_BUILD = 1_000_000_000;
const ID = /^(?:[0-9A-F]{6}|[0-9A-HJKMNP-TV-Z]{8})$/; // the first reports have six digits

export const MAX_ANSWER_BYTES = 4 * 1024;

// One object keeps what the developers answered. Reports without an answer are not in here.
export class Answers {
    constructor(state) {
        this.storage = state.storage;
    }

    async fetch(request) {
        const { ids, answer } = await request.json();
        if (answer === undefined) {
            const kept = await Promise.all(ids.map((id) => this.storage.get(id)));
            return Response.json(Object.fromEntries(ids.map((id, i) => [id, kept[i]]).filter(([, found]) => found)));
        }
        await Promise.all(ids.map((id) => (answer === null ? this.storage.delete(id) : this.storage.put(id, answer))));
        return Response.json({});
    }
}

export function readIds(ids) {
    if (!Array.isArray(ids) || !ids.length || ids.length > MAX_IDS) throw new Rejected(400, "invalid_ids");
    if (!ids.every((id) => typeof id === "string" && ID.test(id))) throw new Rejected(400, "invalid_ids");
    return [...new Set(ids)];
}

export function readAnswer({ state, build = 0, note = "" }) {
    if (state === "none") return null;
    if (!STATES.includes(state)) throw new Rejected(400, "invalid_state");
    if (!Number.isInteger(build) || build < 0 || build > MAX_BUILD) throw new Rejected(400, "invalid_build");
    const answer = { state };
    if (state === "fixed" && build) answer.build = build;
    const text = clean(note, MAX_NOTE, "note").replace(/\s+/g, " ");
    if (text) answer.note = text;
    return answer;
}

export async function mayAnswer(request, token) {
    const given = request.headers.get("authorization") ?? "";
    if (!token || !given.startsWith("Bearer ")) return false;
    // Digests have one length and tell nothing about how much of the token was right.
    const [a, b] = await Promise.all([given.slice(7), token].map((text) => crypto.subtle.digest("SHA-256", new TextEncoder().encode(text))));
    const [left, right] = [new Uint8Array(a), new Uint8Array(b)];
    return left.reduce((difference, byte, i) => difference | (byte ^ right[i]), 0) === 0;
}
