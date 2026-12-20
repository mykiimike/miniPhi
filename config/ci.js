#!/usr/bin/env node
/* Firmware matrix for CI: every listed board, built once per crypto group.
 * Each build adds the group to the board defaults. A module that needs an
 * accelerator the MCU does not declare is dropped from that build. A build
 * the RAM budget refuses, or the linker cannot place, is reported as
 * skipped or toobig, not as a failure. SELFTEST links every algorithm of the
 * group through its known-answer checks, so the sizes count the code.
 *
 *   node config/ci.js [board[:group]] ...
 *
 * Writes build-ci-<board>-<group>/ next to build/. Exits 1 when a build that
 * resolved fails to compile or link. */

import fs from "fs"
import os from "os"
import path from "path"
import { spawnSync } from "child_process"
import { fileURLToPath } from "url"
import { loadCatalog } from "./catalog.js"
import { analyze, boardSelection, neededDevices } from "./resolve.js"
import { buildFiles, writeBuild } from "./generate.js"
import { runGenerate } from "./prepare.js"

const here = path.dirname(fileURLToPath(import.meta.url))
const root = path.resolve(here, "..")

const BOARDS = ["ak-stm32-lkit", "stm32-e407", "rp2350-lcd-147", "xiao-esp32c3", "xiao-esp32c6", "esp32-1"]
const ECC = ["CRYPTO_BN", "CRYPTO_SIGN", "CRYPTO_SIGN_ECDSA_P256", "CRYPTO_SIGN_ECDSA_P384", "CRYPTO_SIGN_ECDSA_P521", "CRYPTO_SIGN_SM2", "CRYPTO_SIGN_ECDSA_SECP256K1", "CRYPTO_SIGN_ECDSA_BRAINPOOLP256R1", "CRYPTO_SIGN_ECDSA_BRAINPOOLP384R1", "CRYPTO_SIGN_ECDSA_BRAINPOOLP512R1", "CRYPTO_RNG", "CRYPTO_RNG_HSM", "CRYPTO_SELFTEST"]
const GROUPS = {
	base: [],
	sym: ["CRYPTO_CT", "CRYPTO_LOCK", "CRYPTO_CIPHER", "CRYPTO_CIPHER_AES", "CRYPTO_CIPHER_CAMELLIA", "CRYPTO_CIPHER_ARIA", "CRYPTO_CIPHER_SM4", "CRYPTO_CIPHER_TWOFISH", "CRYPTO_CIPHER_SERPENT", "CRYPTO_CIPHER_CHACHA20", "CRYPTO_CIPHER_XTS", "CRYPTO_HASH", "CRYPTO_HASH_ASCON", "CRYPTO_HASH_BLAKE2", "CRYPTO_HASH_SM3", "CRYPTO_HASH_SHA1", "CRYPTO_HASH_SHA256", "CRYPTO_HASH_SHA384", "CRYPTO_HASH_SHA512", "CRYPTO_HASH_SHAKE", "CRYPTO_KDF", "CRYPTO_KDF_HKDF", "CRYPTO_KDF_ARGON2", "CRYPTO_KDF_PBKDF2", "CRYPTO_KDF_SCRYPT", "CRYPTO_KDF_SP800108", "CRYPTO_MAC", "CRYPTO_MAC_HMAC", "CRYPTO_MAC_POLY1305", "CRYPTO_MAC_SIPHASH", "CRYPTO_MAC_CMAC", "CRYPTO_MAC_KMAC", "CRYPTO_MODE", "CRYPTO_MODE_ASCON", "CRYPTO_MODE_ISAP", "CRYPTO_MODE_CBC", "CRYPTO_MODE_CCM", "CRYPTO_MODE_CHACHA20_POLY1305", "CRYPTO_MODE_CTR", "CRYPTO_MODE_GCM", "CRYPTO_RNG", "CRYPTO_RNG_HMAC_DRBG", "CRYPTO_RNG_HSM", "CRYPTO_FUSE", "CRYPTO_SELFTEST"],
	blake3: ["CRYPTO_HASH_BLAKE3", "CRYPTO_SELFTEST"],
	classic: ["CRYPTO_BN", "CRYPTO_SIGN", "CRYPTO_SIGN_ECDSA_P256", "CRYPTO_SIGN_EDDSA_ED25519", "CRYPTO_SIGN_EDDSA_ED448", "CRYPTO_SIGN_RSA", "CRYPTO_KEM", "CRYPTO_KEM_DHKEM_X25519", "CRYPTO_KEM_DHKEM_X448", "CRYPTO_KEM_RSA", "CRYPTO_RNG", "CRYPTO_RNG_HSM", "CRYPTO_SELFTEST", "CRYPTO_KEM_DHKEM_P256", "CRYPTO_ECC_RISTRETTO255", "CRYPTO_ECC_DECAF448", "CRYPTO_ECC_PALLAS", "CRYPTO_ECC_VESTA", "CRYPTO_ECC_BLS12_381"],
	ecc: ECC,
	"ecc-sca": ECC,
	pqkem: ["CRYPTO_KEM", "CRYPTO_KEM_MLKEM", "CRYPTO_KEM_HQC", "CRYPTO_RNG", "CRYPTO_RNG_HSM", "CRYPTO_SELFTEST"],
	pqsign: ["CRYPTO_SIGN", "CRYPTO_SIGN_MLDSA", "CRYPTO_SIGN_FNDSA", "CRYPTO_SIGN_LMS", "CRYPTO_SIGN_UOV", "CRYPTO_SIGN_SLH", "CRYPTO_SIGN_MAYO", "CRYPTO_RNG", "CRYPTO_RNG_HSM", "CRYPTO_SELFTEST"],
}

const args = process.argv.slice(2)
const jobs = args.length
	? args.map((arg) => arg.split(":")).flatMap(([board, group]) => (group ? [group] : Object.keys(GROUPS)).map((g) => [board, g]))
	: BOARDS.flatMap((board) => Object.keys(GROUPS).map((group) => [board, group]))

const catalog = await loadCatalog(root, [])
/* the app carries main() and the Cryptography page that calls the modules */
const APP = "sysinfo"
const appRecord = catalog.apps.find((record) => record.name === APP)
const appModules = (appRecord && appRecord.data.requires) || []
const exists = (rel) => fs.existsSync(path.resolve(root, rel))
const results = []

for (const [boardName, group] of jobs) {
	const board = catalog.boards.find((record) => record.name === boardName)
	if (!board || !GROUPS[group]) {
		results.push({ boardName, group, status: "unknown" })
		continue
	}
	const base = { ...boardSelection(catalog, board), app: APP }
	// The BLAKE3 self-test reserves a tree context; enable it in its own CI profile.
	if (group === "blake3")
		base.settings = { ...base.settings, MP_CRYPTO_SELFTEST_BLAKE3: true }
	if (group === "ecc-sca")
		base.settings = { ...base.settings, MP_CRYPTO_SCA: true }
	let modules = [...new Set([...(base.modules || []), ...appModules, ...GROUPS[group]])]
	const dropped = []
	let analysis
	for (;;) {
		const selection = { ...base, modules, devices: neededDevices(catalog, { ...base, modules }) }
		analysis = analyze(catalog, selection, exists)
		const missing = analysis.issues
			.filter((item) => item.level === "error" && /needs an accelerator/.test(item.text))
			.map((item) => item.text.split(" ")[0])
			.filter((name) => modules.includes(name))
		if (!missing.length)
			break
		dropped.push(...missing)
		modules = modules.filter((name) => !missing.includes(name))
	}
	const selection = { ...base, modules, devices: neededDevices(catalog, { ...base, modules }) }
	const errors = analysis.issues.filter((item) => item.level === "error").map((item) => item.text)
	if (!analysis.target || errors.length) {
		const ram = errors.every((text) => /^Declared RAM/.test(text))
		results.push({ boardName, group, status: ram ? "skipped" : "invalid", note: errors.join(" / "), dropped })
		continue
	}
	const out = "build-ci-" + boardName + "-" + group
	const files = { ...buildFiles(analysis, selection), ...(await runGenerate(root, catalog, analysis, selection)) }
	writeBuild(root, analysis, files, out)
	const run = spawnSync("make", ["-C", path.join(root, out), "-j" + Math.max(1, os.cpus().length)], { encoding: "utf8" })
	const log = (run.stdout || "") + (run.stderr || "")
	fs.writeFileSync(path.join(root, out, "ci.log"), log)
	const size = log.match(/^\s*(\d+)\s+(\d+)\s+(\d+)\s+\d+\s+[0-9a-f]+\s+miniphi\.elf$/m)
	results.push({
		boardName, group, dropped,
		status: run.status === 0 ? "ok" : /will not fit|overflowed by/.test(log) ? "toobig" : "failed",
		note: run.status === 0 ? null : (log.split("\n").find((line) => /error/.test(line)) || "make failed"),
		size: size ? { text: +size[1], data: +size[2], bss: +size[3] } : null,
	})
}

for (const item of results) {
	const size = item.size ? " text " + item.size.text + " data " + item.size.data + " bss " + item.size.bss : ""
	const drop = item.dropped && item.dropped.length ? " (no accelerator: " + item.dropped.join(", ") + ")" : ""
	console.log(item.status.padEnd(8) + " " + item.boardName + ":" + item.group + size + drop + (item.note ? " -- " + item.note : ""))
}
process.exit(results.some((item) => item.status === "failed" || item.status === "invalid" || item.status === "unknown") ? 1 : 0)
