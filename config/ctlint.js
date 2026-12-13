/* Compiled-code lint of the crypto modules: variable-time instructions per target.
 *
 * A module that declares ctlint in its _phi.js is checked: its first host test
 * (which #includes the module source) is compiled at -O2 for each target, the
 * functions defined in the module sources are disassembled, and any division,
 * libgcc division or long-multiply helper, and on a mulVartime core any long
 * multiply, is an error unless the function is in ctlint.exempt (public data
 * only, verification for instance). A local #include "file.c" is read too, so a
 * part kept in its own file is still checked. When those sources mention
 * MP_CRYPTO_SCA the same test is compiled again with that macro, which is how
 * the masked functions get into the object. This proves the absence of those
 * instructions, not constant time: secret-dependent branches and addresses are
 * not visible here.
 *
 * node config/ctlint.js           checks the modules that declare ctlint
 * node config/ctlint.js --all     reports every crypto module, fails on none
 * node config/ctlint.js NAME...   restricts to those module names
 */

import { spawnSync } from "node:child_process"
import fs from "node:fs"
import os from "node:os"
import path from "node:path"
import { fileURLToPath } from "node:url"
import { loadCatalog } from "./catalog.js"

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..")
const riscv = (process.env.RISCV_GCC_ROOT || path.join(os.homedir(), ".local/riscv32-esp-elf")) + "/bin/riscv32-esp-elf-"
const xtensa = (process.env.XTENSA_GCC_ROOT || path.join(os.homedir(), ".local/xtensa-esp-elf")) + "/bin/"
const arm = (process.env.ARM_GCC_ROOT ? process.env.ARM_GCC_ROOT + "/bin/" : "") + "arm-none-eabi-"

const armDiv = ["udiv", "sdiv"]
const armLongMul = ["umull", "smull", "umlal", "smlal", "umaal"]
const targets = [
	{ name: "cortex-m3", prefix: arm, flags: ["-mcpu=cortex-m3", "-mthumb", "-DMP_ARCH_MUL_VARTIME=1"], forbid: [...armDiv, ...armLongMul] },
	{ name: "cortex-m4", prefix: arm, flags: ["-mcpu=cortex-m4", "-mthumb"], forbid: armDiv },
	{ name: "cortex-m33", prefix: arm, flags: ["-mcpu=cortex-m33", "-mthumb"], forbid: armDiv },
	{ name: "rv32imc", prefix: riscv, flags: ["-march=rv32imc_zicsr", "-mabi=ilp32"], forbid: ["div", "divu", "rem", "remu"] },
	{ name: "rv32imac", prefix: riscv, flags: ["-march=rv32imac_zicsr", "-mabi=ilp32"], forbid: ["div", "divu", "rem", "remu"] },
	{ name: "esp32", prefix: xtensa + "xtensa-esp32-elf-", flags: ["-mlongcalls"], forbid: ["quou", "quos", "remu", "rems"] },
	{ name: "esp32s3", prefix: xtensa + "xtensa-esp32s3-elf-", flags: ["-mlongcalls"], forbid: ["quou", "quos", "remu", "rems"] },
]
/* libgcc helpers: divisions are data-dependent loops, and a long multiply helper is not audited */
const helper = /^__(aeabi_(uldivmod|ldivmod|uidiv|uidivmod|idiv|idivmod|lmul)|(u?)(div|mod)(si|di)3|udivmoddi4|divmoddi4|muldi3|mulsi3)$/

const args = process.argv.slice(2)
const all = args.includes("--all")
const only = new Set(args.filter((arg) => !arg.startsWith("--")).map((arg) => arg.toUpperCase()))

function defined(file, seen = new Set()) {
	const abs = path.resolve(root, file)
	const names = new Set()
	if (seen.has(abs) || !fs.existsSync(abs))
		return { names, sca: false }
	seen.add(abs)
	const text = fs.readFileSync(abs, "utf8")
	const re = /^(?:static\s+|inline\s+|const\s+|unsigned\s+|signed\s+)*[A-Za-z_][\w]*[\s*]+([A-Za-z_]\w*)\s*\([^;{]*\)\s*\{/gm
	let m
	while ((m = re.exec(text)))
		names.add(m[1])
	let sca = text.includes("MP_CRYPTO_SCA")
	const inc = /^\s*#include "([^"]+\.c)"/gm
	let im
	while ((im = inc.exec(text))) {
		const child = path.relative(root, path.resolve(path.dirname(abs), im[1]))
		const sub = defined(child, seen)
		for (const name of sub.names)
			names.add(name)
		sca = sca || sub.sca
	}
	return { names, sca }
}

function tool(target, name) {
	return target.prefix + name
}

function scan(target, object, names) {
	const dump = spawnSync(tool(target, "objdump"), ["-dr", object], { encoding: "utf8", maxBuffer: 1 << 28 })
	if (dump.status !== 0)
		return { error: dump.stderr || "objdump failed" }
	const found = new Map()
	let current = null
	for (const line of dump.stdout.split("\n")) {
		const head = /^[0-9a-f]+ <([^>]+)>:$/.exec(line)
		if (head) {
			if (head[1].startsWith("."))
				continue
			const base = head[1].replace(/\.(constprop|isra|part|cold)\.\d+.*$/, "")
			current = names.has(base) ? base : null
			continue
		}
		if (!current)
			continue
		const reloc = /R_\w+\s+([\w.$]+)/.exec(line)
		if (reloc && /^\s+[0-9a-f]+: R_/.test(line)) {
			if (helper.test(reloc[1]))
				found.set(current, (found.get(current) || new Set()).add("call " + reloc[1]))
			continue
		}
		const parts = line.split("\t")
		if (parts.length < 3 || !/^\s*[0-9a-f]+:$/.test(parts[0]))
			continue
		const mnemonic = parts[2].trim().split(/[\s.]/)[0]
		if (target.forbid.includes(mnemonic))
			found.set(current, (found.get(current) || new Set()).add(mnemonic))
	}
	return { found }
}

const catalog = await loadCatalog(root)
const modules = catalog.modules.filter((record) => {
	if (only.size)
		return only.has(record.name)
	if (all)
		return record.dir.includes("common/crypto/") && (record.data.tests || []).length
	return !!record.data.ctlint
})

const tmp = fs.mkdtempSync(path.join(os.tmpdir(), "miniphi-ctlint-"))
const missing = new Set()
let errors = 0

for (const record of modules) {
	const test = (record.data.tests || [])[0]
	const exempt = new Set((record.data.ctlint && record.data.ctlint.exempt) || [])
	const enforced = !!record.data.ctlint && !all
	if (!test) {
		console.error(record.name + ": no host test to compile")
		errors++
		continue
	}
	const names = new Set()
	let sca = false
	for (const source of record.data.sources || []) {
		const got = defined(source)
		for (const name of got.names)
			names.add(name)
		sca = sca || got.sca
	}
	const passes = [""]
	if (sca)
		passes.push(" sca")
	for (const target of targets) {
		const cc = tool(target, "gcc")
		if (missing.has(cc))
			continue
		for (const pass of passes) {
			const object = path.join(tmp, record.name + "-" + target.name + pass.trim() + ".o")
			const compile = spawnSync(cc, [
				...target.flags, ...(pass ? ["-DMP_CRYPTO_SCA=1"] : []),
				"-std=c99", "-O2", "-ffunction-sections", "-fdata-sections",
				"-I" + path.join(root, "common", "test"), "-I" + path.join(root, "common"),
				"-c", path.join(root, test), "-o", object,
			], { encoding: "utf8" })
			const where = record.name + " " + target.name + pass
			if (compile.error) {
				missing.add(cc)
				console.error(target.name + ": " + cc + " not found, skipped")
				break
			}
			if (compile.status !== 0) {
				console.error(where + ": does not compile")
				process.stderr.write(compile.stderr)
				errors++
				continue
			}
			const { found, error } = scan(target, object, names)
			if (error) {
				console.error(where + ": " + error)
				errors++
				continue
			}
			const lines = []
			for (const [name, what] of [...found.entries()].sort()) {
				const allowed = exempt.has(name)
				if (!allowed && enforced)
					errors++
				lines.push("  " + (allowed ? "exempt " : enforced ? "ERROR  " : "       ") + name + ": " + [...what].sort().join(", "))
			}
			console.log(where + (lines.length ? "" : " clean"))
			for (const line of lines)
				console.log(line)
		}
	}
}

fs.rmSync(tmp, { recursive: true, force: true })
if (errors) {
	console.error(errors + " ctlint error" + (errors === 1 ? "" : "s"))
	process.exit(1)
}
