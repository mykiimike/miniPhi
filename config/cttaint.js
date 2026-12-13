/* Secret-taint check (ctgrind via MemorySanitizer).
 *
 * node config/cttaint.js
 * node config/cttaint.js aes x25519
 *
 * Each common/test/cttaint/*.c is compiled with clang -fsanitize=memory
 * -fsanitize-memory-track-origins at -O1 and at -O2, plus the host include
 * path from config/test.js. A harness whose first lines contain "cttaint-sca"
 * is built again with -DMP_CRYPTO_SCA=1 (mask entropy comes from the host
 * mp.h stand-in, /dev/urandom).
 *
 * mp_ct_barrier is an empty asm, and MemorySanitizer treats an asm output as
 * initialised. -DMP_CT_TAINT makes ct.h copy the input's shadow onto the
 * output, so a secret stays tainted through the barrier. Any warning still
 * attributed to the barrier frame is not a branch or an index and is skipped.
 * -fno-sanitize-memory-param-retval is set so a secret returned from a
 * function is not, by itself, a report. Warnings that remain are branches
 * and address calculations.
 * The first other report is printed. Recover is on so a later real use is
 * still visible after a barrier warning. Exit 1 if any harness reports,
 * fails to compile, or does not finish.
 */

import { spawn, spawnSync } from "node:child_process"
import fs from "node:fs"
import os from "node:os"
import path from "node:path"
import { fileURLToPath } from "node:url"

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..")
const dir = path.join(root, "common", "test", "cttaint")
const include = [
	"-I" + path.join(root, "common", "test"),
	"-I" + path.join(root, "common"),
]
const only = process.argv.slice(2).filter((arg) => !arg.startsWith("--"))
const msan = [
	"-fsanitize=memory",
	"-fsanitize-recover=memory",
	"-fno-sanitize-memory-param-retval",
	"-fsanitize-memory-track-origins",
	"-fno-omit-frame-pointer",
	"-g",
	"-DMP_CT_TAINT",
]
const cflags = ["-std=c99", "-Wall", "-Wextra", "-Werror", "-pthread", ...include, ...msan]
const runEnv = {
	...process.env,
	MSAN_OPTIONS: "halt_on_error=0:symbolize=0:print_summary=0:color=never:exitcode=0:malloc_context_size=2",
}
const limitMs = 12 * 60 * 1000

function symbolizer() {
	for (const name of ["llvm-symbolizer-19", "llvm-symbolizer"]) {
		const found = spawnSync("bash", ["-lc", "command -v " + name], { encoding: "utf8" })
		if (found.status === 0 && found.stdout.trim())
			return found.stdout.trim()
	}
	return null
}

const sym = symbolizer()
const symCache = new Map()

function symbolize(bin, off) {
	const key = bin + ":" + off
	if (symCache.has(key))
		return symCache.get(key)
	let frames = []
	if (sym) {
		const out = spawnSync(sym, ["--inlining=true", "--exe=" + bin, "0x" + off], { encoding: "utf8" })
		const lines = (out.stdout || "").split("\n")
		for (let i = 0; i + 1 < lines.length; i += 2) {
			if (!lines[i] && !lines[i + 1])
				break
			if (!lines[i])
				break
			frames.push({ func: lines[i].trim(), loc: (lines[i + 1] || "").trim() })
		}
	}
	symCache.set(key, frames)
	return frames
}

function projectFrame(frames) {
	for (const frame of frames) {
		const loc = frame.loc || ""
		if (loc.includes("compiler-rt") || loc.includes("/sanitizer/") || loc.includes("msan_"))
			continue
		if (frame.func.startsWith("__msan") || frame.func.startsWith("__interceptor"))
			continue
		if (loc.startsWith("??"))
			continue
		return frame
	}
	return frames[0] || null
}

function isBarrier(frame) {
	if (!frame)
		return false
	const func = frame.func || ""
	return func === "mp_ct_barrier" || func.startsWith("mp_ct_barrier.")
		|| func === "mp_ct_barrier64" || func.startsWith("mp_ct_barrier64.")
}

function place(frame) {
	if (!frame)
		return "unknown"
	const m = /^(.*):(\d+):\d+$/.exec(frame.loc || "")
	let file = m ? m[1] : (frame.loc || "??")
	const line = m ? m[2] : "?"
	file = file.replace(/ \(inlined by\)$/, "")
	if (path.isAbsolute(file))
		file = path.relative(root, file)
	file = path.normalize(file)
	return file + ":" + line + " " + (frame.func || "??")
}

function classify(bin, offsets) {
	for (const off of offsets) {
		const frames = []
		for (const one of off)
			frames.push(...symbolize(bin, one))
		const frame = projectFrame(frames)
		if (isBarrier(frame))
			continue
		if (!frame)
			return { tainted: true, where: "unsymbolized +0x" + off[0] }
		return { tainted: true, where: place(frame) }
	}
	return { tainted: false }
}

function runOne(bin) {
	return new Promise((resolve) => {
		const child = spawn(bin, [], { env: runEnv })
		let buf = ""
		const offsets = []
		const seen = new Set()
		let grab = false
		let stack = []
		let timed = false
		const timer = setTimeout(() => {
			timed = true
			child.kill("SIGKILL")
		}, limitMs)
		function note(off) {
			const key = off.join(",")
			if (seen.has(key))
				return
			seen.add(key)
			offsets.push(off)
		}
		function take(chunk) {
			buf += chunk
			let nl
			while ((nl = buf.indexOf("\n")) >= 0) {
				const line = buf.slice(0, nl)
				buf = buf.slice(nl + 1)
				if (line.includes("WARNING: MemorySanitizer")) {
					grab = true
					stack = []
					continue
				}
				if (!grab)
					continue
				const frame = /#(\d+)\s+0x[0-9a-f]+\s+\((.+)\+0x([0-9a-f]+)\)/.exec(line)
				if (frame) {
					stack.push(frame[3])
					continue
				}
				if (stack.length) {
					note(stack)
					grab = false
					stack = []
				}
			}
		}
		child.stderr.on("data", (chunk) => take(chunk.toString("utf8")))
		child.stdout.on("data", () => {})
		child.on("error", (err) => {
			clearTimeout(timer)
			resolve({ error: err.message })
		})
		child.on("close", (code, signal) => {
			clearTimeout(timer)
			if (buf.length)
				take("\n")
			if (timed)
				resolve({ error: "timeout" })
			else if (signal && signal !== "SIGTERM")
				resolve({ error: "signal " + signal })
			else if (code && code !== 0)
				resolve({ error: "exit " + code, ...classify(bin, offsets) })
			else
				resolve(classify(bin, offsets))
		})
	})
}

const files = fs.readdirSync(dir).filter((name) => name.endsWith(".c")).sort()
const harnesses = files.filter((name) => {
	if (!only.length)
		return true
	const rel = path.join("common", "test", "cttaint", name)
	return only.some((part) => name.includes(part) || (rel.includes(part) && !path.join("common", "test", "cttaint").includes(part)))
})

if (!harnesses.length) {
	console.error("no harnesses")
	process.exit(1)
}
if (!sym) {
	console.error("llvm-symbolizer not found")
	process.exit(1)
}

let failed = 0

for (const name of harnesses) {
	const src = path.join(dir, name)
	const rel = path.join("common", "test", "cttaint", name)
	const text = fs.readFileSync(src, "utf8").slice(0, 400)
	const sca = text.includes("cttaint-sca")
	const configs = [
		{ label: "-O1", flags: ["-O1"] },
		{ label: "-O2", flags: ["-O2"] },
	]
	if (sca) {
		configs.splice(1, 0, { label: "-O1 SCA", flags: ["-O1", "-DMP_CRYPTO_SCA=1"] })
		configs.push({ label: "-O2 SCA", flags: ["-O2", "-DMP_CRYPTO_SCA=1"] })
	}
	for (const config of configs) {
		const out = path.join(os.tmpdir(), "cttaint-" + name.replace(/\.c$/, "") + "-" + config.label.replace(/\s/g, "") + "-" + process.pid)
		const compile = spawnSync("clang", [...cflags, ...config.flags, src, "-o", out, "-lm"], { encoding: "utf8" })
		if (compile.status !== 0) {
			console.log(rel + " " + config.label + " compile-failed")
			process.stderr.write(compile.stderr || compile.stdout || "")
			failed++
			continue
		}
		const result = await runOne(out)
		fs.rmSync(out, { force: true })
		if (result.error && !result.tainted) {
			console.log(rel + " " + config.label + " error " + result.error)
			failed++
			continue
		}
		if (result.tainted) {
			console.log(rel + " " + config.label + " tainted " + result.where)
			failed++
			continue
		}
		console.log(rel + " " + config.label + " clean")
	}
}

if (failed)
	process.exit(1)
