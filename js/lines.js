// lines.js: what the program "js" runs for demo=js, to try the engine without a
// service. It answers one kind of message:
//
//     {"eval": TEXT}  ->  {"value": ...} or {"error": "..."}
{
    const FOR_EVER = Infinity, ENDPOINT_HAS = 3;
    const MOST_MS = 2000; // for each line

    const words = (error) => {
        try {
            return String(error);
        } catch {
            return "an error that cannot be shown";
        }
    };
    // JSON has no numbers of any length, and nothing for undefined
    const plain = (key, value) =>
        typeof value === "bigint" ? String(value) : value;

    async function answer(text) {
        try {
            const { eval: line } = JSON.parse(text);
            if (typeof line !== "string") throw new Error("eval: a text");
            const { value } = await native.evaluate(line, "line", true);
            return JSON.stringify({ value: (await value) ?? null }, plain);
        } catch (error) {
            return JSON.stringify({ error: words(error) });
        }
    }

    for (;;) {
        const [kind, endpoint] = native.wait(FOR_EVER);
        if (kind !== ENDPOINT_HAS) continue;
        const taken = native.take(endpoint);
        if (typeof taken === "number") continue; // it was too late
        const [text, request] = taken;
        native.limit(MOST_MS);
        answer(text).then((said) => {
            const refused = native.reply(request, said);
            if (refused < 0)
                native.reply(request, `{"error": "no answer: ${refused}"}`);
        });
    }
}
