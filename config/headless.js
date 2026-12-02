#!/usr/bin/env node
/* Writes a build directory from a saved selection without the Electron UI,
 * then optionally runs make in it. For CI and cross-compile checks:
 *
 *   node config/headless.js <config.js> [out] [--make]
 *
 * config.js is a file like build/config.js (export const config = {...}).
 * out defaults to build-headless and must be a plain name: the generated
 * Makefile reaches the sources as ROOT := .. */

import fs from "fs"
import path from "path"
import { spawnSync } from "child_process"
import { fileURLToPath, pathToFileURL } from "url"
import { loadCatalog } from "./catalog.js"
import { analyze, migrateSelection, neededDevices } from "./resolve.js"
import { buildFiles, writeBuild } from "./generate.js"
import { runGenerate, runPrepare } from "./prepare.js"

const here = path.dirname(fileURLToPath(import.meta.url))
const root = path.resolve(here, "..")
const args = process.argv.slice(2)
const make = args.includes("--make")
const [input, out = "build-headless"] = args.filter((arg) => arg !== "--make")

if (!input || out.includes("/") || out === "." || out === "..") {
	console.error("usage: node config/headless.js <config.js> [out] [--make]")
	process.exit(2)
}

const mod = await import(pathToFileURL(path.resolve(input)).href)
if (!mod.config || !mod.config.arch) {
	console.error(input + ": no export const config with an arch")
	process.exit(2)
}
const saved = migrateSelection(mod.config)
const catalog = await loadCatalog(root, saved.externals || [])
const selection = { ...saved, devices: neededDevices(catalog, saved) }
const analysis = analyze(catalog, selection, (rel) => fs.existsSync(path.resolve(root, rel)))

let failed = false
for (const issue of analysis.issues || []) {
	console.log(issue.level + ": " + (issue.text || issue.message || JSON.stringify(issue)))
	failed = failed || issue.level === "error"
}
if (!analysis.target || failed) {
	console.error("selection has errors; nothing written")
	process.exit(1)
}
for (const check of await runPrepare(root, catalog, analysis, selection))
	if (check.level !== "ok")
		console.log(check.level + ": " + check.text)

const files = { ...buildFiles(analysis, selection), ...(await runGenerate(root, catalog, analysis, selection)) }
for (const line of writeBuild(root, analysis, files, out))
	console.log("wrote " + line)

if (make) {
	const run = spawnSync("make", ["-C", path.join(root, out), "-j" + Math.max(1, (await import("os")).cpus().length)], { stdio: "inherit" })
	process.exit(run.status === null ? 1 : run.status)
}
