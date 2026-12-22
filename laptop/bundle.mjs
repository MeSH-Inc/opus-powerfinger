// SPDX-License-Identifier: MIT
// Joins the page, its scripts and the compiled core into one file, because a
// page opened straight from a disk can't load any others.
import { readFileSync, writeFileSync } from "node:fs";

const [core, output] = process.argv.slice(2);
const here = (name) => readFileSync(new URL(name, import.meta.url), "utf8");
const script = ["device.js", "tasks.js", "page.js"]
  .map((name) => here(name).replace(/^import .*;\n/gm, "").replace(/^export /gm, ""))
  .join("\n");
const bytes = readFileSync(core).toString("base64");
const mark = "/* laptop-test */";
const page = here("page.html");

if (!page.includes(mark) || /^\s*(import|export) /m.test(script) || script.includes("</script")) {
  throw new Error("The page can't be joined up");
}
writeFileSync(output, page.replace(mark, () =>
  `const CORE = Uint8Array.from(atob("${bytes}"), (one) => one.charCodeAt(0));\n${script}`));
