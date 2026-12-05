let LOIS_MODULE = null;

let loisInputResolver = null;

function terminal() {
    return document.getElementById("terminal");
}

function output() {
    return document.getElementById("output");
}

function scrollTerminal() {
    const t = terminal();

    if (t)
        t.scrollTop = t.scrollHeight;
}

/*
 * C calls this whenever LOIS writes output.
 */
window.loisTerminalWrite = function(text) {
    if (!text)
        return;

    const out = output();

    if (!out)
        return;

    out.appendChild(document.createTextNode(text));

    scrollTerminal();
};

/*
 * C calls this when LOIS needs input.
 */
window.loisRequestInput = function(resolve) {
    const area =
        document.getElementById("input-area");

    const input =
        document.getElementById("console-input");

    if (!area || !input) {
        resolve("");
        return;
    }

    loisInputResolver = resolve;

    const out = output();
    if (out) out.appendChild(area);
    area.hidden = false;

    input.value = "";
    input.focus();

    scrollTerminal();
};

function submitInput() {
    if (!loisInputResolver)
        return;

    const input = document.getElementById("console-input");
    const area = document.getElementById("input-area");
    const value = input.value;

    /*
     * Replace the inline input field with the entered text.
     * Later LOIS output will appear immediately after it.
     */
    const echo = document.createTextNode(value + "\n");

    if (area && area.parentNode) {
        area.parentNode.insertBefore(echo, area);
        area.hidden = true;
    }

    const resolve = loisInputResolver;
    loisInputResolver = null;

    scrollTerminal();

    /*
     * Resume the paused C interpreter.
     */
    resolve(value);
}

async function initLOIS() {
    try {
        LOIS_MODULE = await LOIS();

        const run =
            document.getElementById("run");

        if (run)
            run.disabled = false;

    } catch (error) {
        output().textContent =
            "Failed to load LOIS:\n" +
            String(error);
    }
}

async function runLOIS() {
    const code =
        document.getElementById("code").value;

    const out = output();

    if (!LOIS_MODULE) {
        out.textContent =
            "LOIS is still loading...";

        return;
    }

    /*
     * Fresh terminal. Preserve the input element for future requests.
     */
    const area =
        document.getElementById("input-area");

    if (area) {
        area.hidden = true;
        terminal().appendChild(area);
    }

    out.replaceChildren();
    loisInputResolver = null;

    try {
        const run =
            LOIS_MODULE.cwrap(
                "lois_run_source",
                "string",
                ["string"],
                {
                    async: true
                }
            );

        /*
         * Asyncify pauses here whenever
         * LOIS asks the browser for input.
         */
        await run(code);

        scrollTerminal();

    } catch (error) {
        out.textContent +=
            "\nRuntime error: " +
            String(error);

        scrollTerminal();
    }
}

const LOIS_COMPLETIONS = [
    { label: "output", detail: "write output", insert: "output" },
    { label: "input", detail: "read input", insert: "input" },
    { label: "is", detail: "assignment / text", insert: "is" },
    { label: "if", detail: "conditional", insert: "if condition then\n" },
    { label: "else if", detail: "additional condition", insert: "else if condition then\n" },
    { label: "but if", detail: "alternative condition", insert: "but if condition then\n" },
    { label: "else", detail: "otherwise branch", insert: "else\n" },
    { label: "then", detail: "execute next statement", insert: "then " },
    { label: "repeat", detail: "repeat a block", insert: "repeat 3\nthen " },
    { label: "for", detail: "counting loop", insert: "for i = 1, 10, 1\nthen " },
    { label: "stop", detail: "stop a loop", insert: "stop" },
    { label: "skip", detail: "skip an iteration", insert: "skip" },
    { label: "with", detail: "combine values", insert: "with" },
    { label: "join", detail: "join values", insert: "join" },
    { label: "True", detail: "boolean true", insert: "True" },
    { label: "False", detail: "boolean false", insert: "False" },
    { label: "note:", detail: "single-line comment", insert: "note: " },
    { label: "Square(x)", detail: "function example", insert: "Square(x) = x*x" },
    { label: "rad(x)", detail: "radians helper", insert: "rad(" }
];

function escapeEditorHTML(value) {
    return value.replace(/[&<>"']/g, char => ({
        "&": "&amp;", "<": "&lt;", ">": "&gt;",
        '"': "&quot;", "'": "&#39;"
    })[char]);
}

function highlightLOIS(source) {
    const pattern = /("([^"\\]|\\.)*"|note:.*$|\[[\s\S]*?\]|\b(?:else\s+if|but\s+if)\b|\b(?:True|False)\b|(?<![A-Za-z_])(?:\d+\.?\d*|\.\d+)(?![A-Za-z_])|\b(?:if|else|while|for|repeat|stop|skip|then|is|with|and|or|not|num|text|input|output)\b|\b(?:abs|round|floor|ceil|root|root3|root4|root5|sin|cos|tan|log|ln|rad)\b(?=\s*\()|\bpi\b|\b[A-Za-z_][A-Za-z0-9_]*(?=\s*\([^()\n]*\)\s*=)|\b[A-Za-z_][A-Za-z0-9_]*(?=\s*(?:(?:is)\s*)?\{)|\b[A-Za-z_][A-Za-z0-9_]*(?=\s*\()|\+\+|--|==|!=|>=|<=|[+\-*\/%^><=!]|[{}(),])/gim;

    let result = "";
    let last = 0;
    let match;

    while ((match = pattern.exec(source)) !== null) {
        result += escapeEditorHTML(source.slice(last, match.index));
        const token = match[0];
        let type = "operator";

        if (/^"/.test(token)) type = "string";
        else if (/^note:|^\[[\s\S]*\]$/i.test(token)) type = "comment";
        else if (/^(True|False)$/i.test(token)) type = "boolean";
        else if (/^\d|^\.\d/.test(token)) type = "number";
        else if (/^(else\s+if|but\s+if)$/i.test(token)) type = "conditional";
        else if (/^(abs|round|floor|ceil|root|root3|root4|root5|sin|cos|tan|log|ln|rad)$/i.test(token)) type = "builtin";
        else if (/^pi$/i.test(token)) type = "math";
        else if (/^(input|output)$/i.test(token)) type = "io";
        else if (/^(and|or|not)$/i.test(token)) type = "logical";
        else if (/^(if|else|while|for|repeat|stop|skip|then|is|with|num|text)$/i.test(token)) type = "keyword";
        else if (/^[A-Za-z_]/.test(token)) type = "function";

        result += '<span class="tok-' + type + '">' + escapeEditorHTML(token) + '</span>';
        last = pattern.lastIndex;
    }

    result += escapeEditorHTML(source.slice(last));
    return result + (source.endsWith("\n") ? " " : "");
}
function updateEditorView() {
    const editor = document.getElementById("code");
    const highlighted = document.getElementById("code-highlight");
    const content = document.getElementById("code-highlight-content");
    const gutter = document.getElementById("line-numbers");
    if (!editor || !highlighted || !content || !gutter) return;

    content.innerHTML = highlightLOIS(editor.value);
    gutter.textContent = Array.from(
        { length: Math.max(1, editor.value.split("\n").length) },
        (_, i) => i + 1
    ).join("\n");

    highlighted.scrollTop = editor.scrollTop;
    highlighted.scrollLeft = editor.scrollLeft;
    gutter.scrollTop = editor.scrollTop;
}

function closeCompletions() {
    const popup = document.getElementById("autocomplete");
    if (popup) popup.hidden = true;
}

function showCompletions() {
    const editor = document.getElementById("code");
    const popup = document.getElementById("autocomplete");
    if (!editor || !popup) return;

    const before = editor.value.slice(0, editor.selectionStart);
    const match = before.match(/[A-Za-z_][A-Za-z0-9_]*$/);
    if (!match) {
        closeCompletions();
        return;
    }

    const prefix = match[0].toLowerCase();
    const matches = LOIS_COMPLETIONS.filter(item =>
        item.label.toLowerCase().startsWith(prefix) &&
        item.label.toLowerCase() !== prefix
    ).slice(0, 7);

    if (!matches.length) {
        closeCompletions();
        return;
    }

    popup.replaceChildren();

    matches.forEach((item, index) => {
        const option = document.createElement("div");
        option.className = "autocomplete-item" + (index === 0 ? " active" : "");
        option.setAttribute("role", "option");

        const name = document.createElement("span");
        name.className = "autocomplete-name";
        name.textContent = item.label;

        const detail = document.createElement("small");
        detail.textContent = item.detail;

        option.append(name, detail);
        option.addEventListener("mousedown", event => {
            event.preventDefault();
            insertCompletion(item);
        });
        popup.appendChild(option);
    });

    popup.hidden = false;
    popup.dataset.activeIndex = "0";
    popup._matches = matches;
}

function insertCompletion(item) {
    const editor = document.getElementById("code");
    if (!editor) return;

    const start = editor.selectionStart;
    const end = editor.selectionEnd;
    const before = editor.value.slice(0, start);
    const word = before.match(/[A-Za-z_][A-Za-z0-9_]*$/);
    const from = word ? start - word[0].length : start;

    editor.setRangeText(item.insert, from, end, "end");
    editor.focus();
    updateEditorView();
    closeCompletions();
}

function moveCompletionSelection(direction) {
    const popup = document.getElementById("autocomplete");
    if (!popup || popup.hidden || !popup._matches) return false;

    const options = Array.from(popup.children);
    let index = Number(popup.dataset.activeIndex || 0);
    index = (index + direction + options.length) % options.length;

    options.forEach((option, i) =>
        option.classList.toggle("active", i === index)
    );
    popup.dataset.activeIndex = String(index);
    return true;
}

function acceptCompletion() {
    const popup = document.getElementById("autocomplete");
    if (!popup || popup.hidden || !popup._matches) return false;

    const item = popup._matches[Number(popup.dataset.activeIndex || 0)];
    if (!item) return false;

    insertCompletion(item);
    return true;
}

function setupLOISEditor() {
    const editor = document.getElementById("code");
    if (!editor) return;

    editor.addEventListener("input", () => {
        updateEditorView();
        showCompletions();
    });

    editor.addEventListener("scroll", updateEditorView);

    editor.addEventListener("keydown", event => {
        if (event.key === "ArrowDown" && moveCompletionSelection(1)) {
            event.preventDefault();
        } else if (event.key === "ArrowUp" && moveCompletionSelection(-1)) {
            event.preventDefault();
        } else if ((event.key === "Enter" || event.key === "Tab") && acceptCompletion()) {
            event.preventDefault();
        } else if (event.key === "Escape") {
            closeCompletions();
        } else if (event.key === "Tab") {
            event.preventDefault();
            editor.setRangeText("    ", editor.selectionStart, editor.selectionEnd, "end");
            updateEditorView();
        }
    });

    editor.addEventListener("click", closeCompletions);
    editor.addEventListener("blur", () => setTimeout(closeCompletions, 120));
    updateEditorView();
}

document.addEventListener(
    "DOMContentLoaded",
    function() {

        setupLOISEditor();

        const run =
            document.getElementById("run");

        if (run)
            run.addEventListener(
                "click",
                runLOIS
            );

        const input =
            document.getElementById(
                "console-input"
            );

        if (input) {
            input.addEventListener(
                "keydown",
                function(event) {

                    if (event.key === "Enter") {
                        event.preventDefault();

                        submitInput();
                    }

                }
            );
        }

        initLOIS();
    }
);
