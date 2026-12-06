/* Host leakage tests declared by a module's tvla array in _phi.js.
 * They are not firmware sources.
 *
 * Same compiler flags as config/test.js, plus -O2, -DMP_CRYPTO_SCA=1 and
 * -DMP_CRYPTO_MASK_TVLA. MP_TEST_SAN=1 adds ASan and UBSan. Arguments keep
 * the tests whose path contains one of them. A missing file, a compiler
 * error or a non-zero exit fails the run.
 *
 * Paths in _phi.js are relative to the module directory. The catalog does
 * not rewrite the tvla array (it does rewrite tests).
 */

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
]
const san = process.env.MP_TEST_SAN === "1"
const only = process.argv.slice(2)
const cflags = ["-std=c99", "-Wall", "-Wextra", "-Werror", "-pthread", "-O2", ...include,
	"-DMP_CRYPTO_SCA=1", "-DMP_CRYPTO_MASK_TVLA"]
if (san)
	cflags.push("-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-g")
const runEnv = { ...process.env }
if (san) {
	runEnv.UBSAN_OPTIONS = runEnv.UBSAN_OPTIONS
		? runEnv.UBSAN_OPTIONS + ":halt_on_error=1"
		: "halt_on_error=1"
	runEnv.ASAN_OPTIONS = runEnv.ASAN_OPTIONS
		? runEnv.ASAN_OPTIONS + ":halt_on_error=1"
		: "halt_on_error=1"
}

function resolveTvla(record, rel) {
	const norm = rel.split(path.sep).join("/")
	if (norm.startsWith(record.dir + "/"))
		return norm
	return path.posix.join(record.dir, norm)
}

const catalog = await loadCatalog(root)
const broken = (catalog.problems || []).filter((problem) => problem.level === "error")
if (broken.length) {
	for (const problem of broken)
		console.error(problem.text)
	console.error(broken.length + " catalog error" + (broken.length === 1 ? "" : "s"))
	process.exit(1)
}

let ran = 0
let failed = 0

for (const record of catalog.modules) {
	for (const rel0 of record.data.tvla || []) {
		const rel = resolveTvla(record, rel0)
		if (only.length && !only.some((part) => rel.includes(part)))
			continue
		ran++
		const src = path.join(root, rel)
		const out = path.join(os.tmpdir(), "miniphi-tvla-" + record.name + "-" + path.basename(rel, ".c") + "-" + process.pid)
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
			fs.rmSync(out, { force: true })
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
		if (run.stdout)
			process.stdout.write(run.stdout)
		if (run.stderr)
			process.stderr.write(run.stderr)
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
