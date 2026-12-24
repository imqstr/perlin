const HOUR = 60 * 60 * 1000;
const DAY = 24 * HOUR;

// Without the letters that look like digits. Eight of them make two reports with one number unlikely.
const SYMBOLS = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

// One object counts every report, one after the other.
export class Limits {
    constructor(state, env) {
        this.state = state;
        this.storage = state.storage;
        this.env = env;
    }

    async fetch(request) {
        const question = await request.json();
        return this.state.blockConcurrencyWhile(() => this.count(question));
    }

    async count({ release, address, text, now }) {
        const kept = ((await this.storage.get("reports")) ?? []).filter((report) => now - report.at < DAY);
        if (release) {
            await this.storage.put("reports", kept.filter((report) => report.id !== release));
            return Response.json({});
        }
        let salt = await this.storage.get("salt");
        if (!salt) {
            salt = crypto.randomUUID();
            await this.storage.put("salt", salt);
        }
        const who = await digest(salt + address);
        const what = await digest(salt + text);
        const own = kept.filter((report) => report.who === who);
        const refused =
            kept.some((report) => report.what === what) ? "duplicate"
            : own.filter((report) => now - report.at < HOUR).length >= this.env.PER_HOUR ? "too_many"
            : own.length >= this.env.PER_DAY ? "too_many"
            : kept.length >= this.env.TOTAL_PER_DAY ? "busy"
            : null;
        if (refused) return Response.json({ refused });

        const id = Array.from(crypto.getRandomValues(new Uint8Array(8)), (byte) => SYMBOLS[byte % 32]).join("");
        await this.storage.put("reports", [...kept, { id, at: now, who, what }]);
        return Response.json({ id });
    }
}

async function digest(text) {
    const hash = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(text));
    return btoa(String.fromCharCode(...new Uint8Array(hash).slice(0, 15)));
}
