const HOUR = 60 * 60 * 1000;
const DAY = 24 * HOUR;

// Without the letters that look like digits. Eight of them make two reports with one number unlikely.
const SYMBOLS = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

// One line has as many IPv6 addresses as it likes, so a report counts for its network.
export function networksOf(address) {
    if (!address.includes(":")) return { own: address, near: address.split(".").slice(0, 3).join(".") };
    const [head, tail] = address.toLowerCase().split("::").map((half) => half.split(":").filter(Boolean));
    const groups = tail ? [...head, ...Array(Math.max(0, 8 - head.length - tail.length)).fill("0"), ...tail] : head;
    const numbers = groups.map((group) => group.replace(/^0+(?=.)/, ""));
    return { own: numbers.slice(0, 4).join(":"), near: numbers.slice(0, 3).join(":") };
}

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
        const networks = networksOf(address);
        const [who, near] = await Promise.all([digest(salt + networks.own), digest(salt + "/" + networks.near)]);
        const what = await digest(salt + text);
        const full = (reports, hour, day) =>
            reports.length >= day || reports.filter((report) => now - report.at < HOUR).length >= hour;
        const { PER_HOUR, PER_DAY, NEAR_PER_HOUR, NEAR_PER_DAY, TOTAL_PER_HOUR, TOTAL_PER_DAY } = this.env;
        const refused =
            kept.some((report) => report.what === what) ? "duplicate"
            : full(kept.filter((report) => report.who === who), PER_HOUR, PER_DAY) ? "too_many"
            : full(kept.filter((report) => report.near === near), NEAR_PER_HOUR, NEAR_PER_DAY) ? "too_many"
            : full(kept, TOTAL_PER_HOUR, TOTAL_PER_DAY) ? "busy"
            : null;
        if (refused) return Response.json({ refused });

        const id = Array.from(crypto.getRandomValues(new Uint8Array(8)), (byte) => SYMBOLS[byte % 32]).join("");
        await this.storage.put("reports", [...kept, { id, at: now, who, near, what }]);
        return Response.json({ id });
    }
}

async function digest(text) {
    const hash = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(text));
    return btoa(String.fromCharCode(...new Uint8Array(hash).slice(0, 15)));
}
