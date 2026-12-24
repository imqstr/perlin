const MAX_LOG_BYTES = 1024 * 1024;
export const MAX_BODY_BYTES = 2 * MAX_LOG_BYTES + 64 * 1024;

const FIELDS = {
    kind: 8,
    title: 100,
    description: 3500,
    contact: 64,
    version: 64,
    commit: 40,
    os: 128,
    gpu: 128,
    renderer: 64,
    game: 64,
    place: 16,
};
const KINDS = {
    bug: { label: "Bug", color: 0xe5534b },
    idea: { label: "Idea", color: 0x4c9aff },
    crash: { label: "Crash", color: 0x9b2c2c },
};
const REQUIRED = ["title", "description", "version"];
const LOGS = { log: "perlin.log", previousLog: "perlin.prev.log" };

export class Rejected extends Error {
    constructor(status, code) {
        super(code);
        this.status = status;
    }
}

export function clean(value, limit, name) {
    if (typeof value !== "string") throw new Rejected(400, `invalid_${name}`);
    const text = value.replace(/[\u0000-\u0009\u000b-\u001f\u007f​-‏‪-‮⁦-⁩]/g, " ").trim();
    if (text.length > limit) throw new Rejected(400, `too_long_${name}`);
    return text;
}

export async function readReport(form) {
    let fields;
    try {
        fields = JSON.parse(form.get("report"));
    } catch {
        throw new Rejected(400, "invalid_report");
    }
    if (typeof fields !== "object" || fields === null || Array.isArray(fields)) throw new Rejected(400, "invalid_report");
    const report = {};
    for (const [name, value] of Object.entries(fields)) {
        if (!Object.hasOwn(FIELDS, name)) throw new Rejected(400, "unknown_field");
        report[name] = clean(value, FIELDS[name], name);
    }
    for (const name of REQUIRED) {
        if (!report[name]) throw new Rejected(400, `missing_${name}`);
    }
    report.title = report.title.replace(/\s+/g, " ");
    report.kind ||= "bug";
    if (!Object.hasOwn(KINDS, report.kind)) throw new Rejected(400, "invalid_kind");

    const logs = [];
    for (const [field, name] of Object.entries(LOGS)) {
        const file = form.get(field);
        if (file === null) continue;
        const text = typeof file === "string" ? file : await file.text();
        if (text.length > MAX_LOG_BYTES) throw new Rejected(413, "log_too_large");
        if (text) logs.push({ name, text });
    }
    return { report, logs };
}

// Discord would show links with another text, headings and so on.
export function plain(text) {
    return text.replace(/[\\*_~`|>[\]()#@<-]/g, "\\$&");
}

export function threadName(report) {
    return `${KINDS[report.kind].label}: ${report.title}`.slice(0, 100);
}

export function discordMessage(report, id) {
    const system = [
        ["Version", [report.version, report.commit?.slice(0, 9)]],
        ["Game", [report.game, report.place]],
        ["System", [report.os]],
        ["Graphics", [report.gpu, report.renderer]],
        ["Contact", [report.contact]],
    ];
    return {
        username: "Perlin reports",
        allowed_mentions: { parse: [] },
        embeds: [
            {
                title: plain(threadName(report)).slice(0, 256),
                description: plain(report.description).slice(0, 4096),
                color: KINDS[report.kind].color,
                fields: system
                    .map(([name, values]) => ({ name, value: values.filter(Boolean).map(plain).join(" / ").slice(0, 1024), inline: true }))
                    .filter((field) => field.value),
                footer: { text: id },
            },
        ],
    };
}
