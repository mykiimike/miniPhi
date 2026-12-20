/* Host tests declared by a module's _phi.js. They are not firmware sources. */

import { spawnSync } from "node:child_process"
import fs from "node:fs"
import os from "node:os"
import path from "node:path"
import { fileURLToPath } from "node:url"
import { loadCatalog } from "./catalog.js"

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..")
const include = [
	"-I" + path.join(root, "common", "test"),
	"-I" + path.join(root, "common"),
	"-I" + path.join(root, "common", "system"),
	"-I" + path.join(root, "common", "protection"),
]
/* MP_TEST_SAN=1 adds ASan and UBSan. MP_TEST_TSAN=1 adds TSan
 * (-fsanitize=thread -g -O1). The two sanitizers cannot combine.
 * MP_TEST_SCA=1 builds every test with
 * MP_CRYPTO_SCA, the masked paths. MP_TEST_CFLAGS adds flags split on spaces
 * (-DMP_CRYPTO_SCA_ENCAPS=1). The default command line is unchanged.
 * Arguments keep the tests whose path contains one of them. */
const san = process.env.MP_TEST_SAN === "1"
const tsan = process.env.MP_TEST_TSAN === "1"
const sca = process.env.MP_TEST_SCA === "1"
const only = process.argv.slice(2)
if (san && tsan) {
	console.error("MP_TEST_SAN and MP_TEST_TSAN cannot both be set")
	process.exit(1)
}
const cflags = ["-std=c99", "-Wall", "-Wextra", "-Werror", "-pthread", ...include]
if (san)
	cflags.push("-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-g")
if (tsan)
	cflags.push("-fsanitize=thread", "-g", "-O1")
if (sca)
	cflags.push("-DMP_CRYPTO_SCA=1")
cflags.push(...(process.env.MP_TEST_CFLAGS || "").split(" ").filter(Boolean))
const runEnv = { ...process.env }
if (san) {
	runEnv.UBSAN_OPTIONS = runEnv.UBSAN_OPTIONS
		? runEnv.UBSAN_OPTIONS + ":halt_on_error=1"
		: "halt_on_error=1"
	runEnv.ASAN_OPTIONS = runEnv.ASAN_OPTIONS
		? runEnv.ASAN_OPTIONS + ":halt_on_error=1"
		: "halt_on_error=1"
}
if (tsan) {
	runEnv.TSAN_OPTIONS = runEnv.TSAN_OPTIONS
		? runEnv.TSAN_OPTIONS + ":halt_on_error=1:exitcode=66"
		: "halt_on_error=1:exitcode=66"
}

const catalog = await loadCatalog(root)
const broken = (catalog.problems || []).filter((problem) => problem.level === "error")
if (broken.length) {
	for (const problem of broken)
		console.error(problem.text)
	console.error(broken.length + " catalog error" + (broken.length === 1 ? "" : "s"))
	process.exit(1)
}
const records = [
	catalog.kernel,
	...catalog.modules,
	...catalog.drivers,
	...catalog.archs,
	...catalog.apps,
].filter(Boolean)

let ran = 0
let failed = 0

for (const record of records) {
	for (const rel of record.data.tests || []) {
		if (only.length && !only.some((part) => rel.includes(part)))
			continue
		ran++
		const src = path.join(root, rel)
		const out = path.join(os.tmpdir(), "miniphi-" + path.basename(rel, ".c") + "-" + process.pid)
		if (!fs.existsSync(src)) {
			console.error(rel + " is missing")
			failed++
			continue
		}
		const compile = spawnSync("gcc", [
			...cflags, src, "-o", out, "-lm",
		], { encoding: "utf8" })
		if (compile.status !== 0) {
			console.error(rel)
			process.stderr.write(compile.stderr || compile.stdout || "")
			failed++
			continue
		}
		const run = spawnSync(out, [], { encoding: "utf8", env: runEnv })
		fs.rmSync(out, { force: true })
		if (run.status !== 0) {
			console.error(rel)
			process.stdout.write(run.stdout || "")
			process.stderr.write(run.stderr || "")
			failed++
			continue
		}
		console.log(rel + " ok")
	}
}

if (!ran) {
	console.error("no tests")
	process.exit(1)
}
if (failed) {
	console.error(failed + " failed")
	process.exit(1)
}
