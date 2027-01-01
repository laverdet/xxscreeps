import type { AbstractModule } from '@isolated-vm/experimental';
import type ivm from 'isolated-vm';
import * as crypto from 'node:crypto';
import * as fs from 'node:fs/promises';
import * as util from 'node:util';
import { Agent, Capability, expect, expectComplete } from '@isolated-vm/experimental';
import { bindLinker, makeCachedLoader, makeCompositeLinker, makeRealmLinker } from '@isolated-vm/experimental/utility/linker';
import { resolve } from '@loaderkit/resolve/esm';
import { defaultAsyncFileSystem } from '@loaderkit/resolve/fs';
import { loadTerrain, search } from 'xxscreeps/driver/pathfinder/pathfinder.js';
import { Fn } from 'xxscreeps/functional/fn.js';
import { World } from 'xxscreeps/game/map.js';
import { CostMatrix } from 'xxscreeps/game/pathfinder/index.js';
import { RoomPosition } from 'xxscreeps/game/position.js';
import { TERRAIN_MASK_WALL } from 'xxscreeps/game/terrain.js';
import { getOrSet } from 'xxscreeps/utility/utility.js';

const iterations = Number(process.argv.at(-1)) || 1;
const log = process.argv.includes('--log');
const expectedResult = 'cb11d874';

/**
 * This script is a standalone test for the path finder. It runs a whole bunch of path finding
 * operations on real terrain data from a screeps server. It also verifies that the results are the
 * same as previous runs (kind of). This is also used for profile-guided optimization builds.
 */

// Load terrain into module
const world = new World('test', await fs.readFile('terrain'));
loadTerrain(world);

// Various rooms around my world (stringified function)
const makePositions = () => [
	new RoomPosition(20, 39, 'W5N3'),
	new RoomPosition(31, 20, 'W5N4'),
	new RoomPosition(15, 30, 'W6N5'),
	new RoomPosition(14, 18, 'W7N5'),
	new RoomPosition(16, 41, 'W8N5'),
	new RoomPosition(35, 7, 'W6N2'),
	new RoomPosition(3, 25, 'W5N2'),
	new RoomPosition(4, 40, 'W4N1'),
	new RoomPosition(11, 36, 'W3N1'),
	new RoomPosition(33, 29, 'W2N2'),
	new RoomPosition(45, 5, 'W3N3'),
	new RoomPosition(31, 12, 'W4N4'),
	new RoomPosition(1, 27, 'W5N5'),
	new RoomPosition(17, 14, 'W6N6'),
	new RoomPosition(22, 14, 'W7N7'),
	new RoomPosition(21, 20, 'W8N8'),
	new RoomPosition(25, 33, 'W9N8'),
	new RoomPosition(29, 21, 'W10N10'),
	new RoomPosition(32, 25, 'W1N1'),
	new RoomPosition(34, 29, 'W2N2'),
	new RoomPosition(41, 35, 'W3N8'),
	new RoomPosition(20, 34, 'W3N7'),
	new RoomPosition(44, 33, 'W4N8'),
	new RoomPosition(44, 32, 'W3N7'),
];
const positions = makePositions();
for (const pos of positions) {
	const terrain = world.map.getRoomTerrain(pos.roomName);
	if (terrain.get(pos.x, pos.y) === TERRAIN_MASK_WALL) {
		throw new Error(`Point of interest '${String(pos)}' is a wall`);
	}
}

// Generate deterministic CostMatrix's
const matrices = function() {
	const costMatrix = (roomName: string) => {
		const positions = makePositions();
		const matrix = new CostMatrix();
		const terrain = world.map.getRoomTerrain(roomName);
		for (let yy = 0; yy < 50; ++yy) {
			for (let xx = 0; xx < 50; ++xx) {
				const ii = xx * 50 + yy;
				if (terrain.get(xx, yy) !== TERRAIN_MASK_WALL) {
					const pos = new RoomPosition(xx, yy, roomName);
					const wall = ii % 67 === 0;
					if (wall) {
						const wallPos = positions.some(other => pos.isEqualTo(other));
						if (wallPos) {
							throw new Error(`Wall on point of interest '${String(pos)}'`);
						}
					}
					matrix.set(xx, yy, wall ? 0xff : ii % 3);
				}
			}
		}
		return matrix;
	};
	return Fn.pipe(
		[ 'W1N1', 'W2N2', 'W3N3', 'W3N7', 'W4N1', 'W4N8', 'W5N3', 'W5N5', 'W6N5', 'W7N5', 'W8N5', 'W9N8' ],
		$$ => Fn.map($$, roomName => [ roomName, costMatrix(roomName) ] as const),
		$$ => Fn.fromEntries($$));
}();

// Dispatch pathfinding profile
const dispatch = (update: (result: unknown) => void) => {
	const positions = makePositions();
	for (let count = 0; count < iterations; ++count) {
		// Find every point to every other point
		// nb: This pair hits max rooms of 64
		// [RoomPosition W1N1 {32, 25}] [RoomPosition W6N2 {35, 7}]
		for (const [ ii, one ] of positions.entries()) {
			for (const [ jj, two ] of positions.entries()) {
				if (ii === jj) continue;
				const ret = search(
					one,
					[ { range: ii % 3, pos: two } ],
					{
						plainCost: 1,
						swampCost: 5,
						maxRooms: 64,
						heuristicWeight: ii % 7 === 0 ? 1 : 1.2,
						roomCallback: ii % 2 === 0 ? roomName => matrices[roomName] : undefined,
					},
				);
				update(ret);
			}
		}
	}
	// Perform one recursive search
	const pos1 = new RoomPosition(17, 47, 'W4N2');
	const pos2 = new RoomPosition(36, 9, 'W4N2');
	search(pos1, pos2, {
		roomCallback: () => {
			update(search(pos1, pos2));
		},
	});
};

// The checksum covers every result, in order
const hash = crypto.createHash('sha256');
const updateJson = (json: unknown) => {
	const string = String(json);
	hash.update(string);
	if (log) {
		console.log(util.inspect(JSON.parse(string), { depth: null, maxArrayLength: null }));
	}
};
const report = (start: [ number, number ]) => {
	const time = process.hrtime(start);
	console.log(time[0] + time[1] / 1e9);
	const checksum = hash.digest('hex').slice(0, 8);
	if (iterations === 1 && checksum !== expectedResult) {
		console.error('Incorrect results! ' + checksum);
		process.exit(1);
	}
};

// Shared by the sandbox hosts: the entry module, its resolver, and source text for virtual modules.
// `xxscreeps:hook` and `xxscreeps:pathfinder` are the host's `update` callback and native module.
const entrySource = `
	import { update } from 'xxscreeps:hook';
	import { CostMatrix } from 'xxscreeps/game/pathfinder/index.js';
	import { RoomPosition } from 'xxscreeps/game/position.js';
	import { search } from 'xxscreeps/driver/pathfinder/pathfinder.js';
	import { Fn } from 'xxscreeps/functional/fn.js';
	const iterations = ${iterations};
	const makePositions = ${String(makePositions)};
	const dispatch = ${String(dispatch)};
	dispatch(result => update(JSON.stringify(result)));
`;
const resolver = async (specifier: string, referrer?: string) => {
	switch (specifier) {
		case '#pf': return 'xxscreeps:pathfinder';
		default: return async function() {
			const alias = function() {
				switch (specifier) {
					case 'tslib': return 'tslib/tslib.es6.mjs';
					case 'xxscreeps:private-symbol': return 'xxscreeps/driver/private/symbol/unsafe.js';
					case 'xxscreeps/engine/schema/build/index.js': return 'xxscreeps/engine/schema/build/runtime.js';
					default: return specifier;
				}
			}();
			const { url } = await resolve(defaultAsyncFileSystem, alias, new URL(referrer ?? import.meta.url));
			return url.href;
		}();
	}
};
const sourceText = async (url: string) => {
	if (url.startsWith('xxscreeps:')) {
		switch (url) {
			case 'xxscreeps:mods/constants': return 'export {};';
			case 'xxscreeps:packages': return 'export default [];';
			default: throw new Error(`Unknown virtual module: ${url}`);
		}
	} else {
		return fs.readFile(new URL(url), 'utf8');
	}
};

if (process.argv.includes('--with-sandbox')) {
	// `@isolated-vm/experimental` sandbox module
	const { module: pathfinderModule } = await import('@xxscreeps/pathfinder/isolated-v8');
	await using agent = await Agent.create();
	const hook = new Capability({ update: Capability.void(updateJson) });
	const realm = expect(await agent.createRealm({ capabilities: { 'xxscreeps:hook': hook } }));
	const loader = () => async (url: string): Promise<AbstractModule> => {
		switch (url) {
			case 'xxscreeps:pathfinder': return expect(await pathfinderModule.instantiate(realm));
			default: return expectComplete(await agent.compileModule(await sourceText(url), { origin: { name: url } }));
		}
	};
	const linker = makeCompositeLinker(makeRealmLinker(realm), { resolver, loader: makeCachedLoader(loader) });
	const module = expectComplete(await agent.compileModule(entrySource));
	const global = await realm.acquireGlobalObject();
	await global.set('matrices', matrices);
	await module.link(realm, bindLinker(linker, agent));
	const start = process.hrtime();
	expectComplete(await module.evaluate(realm));
	report(start);

} else if (process.argv.includes('--with-isolated-vm')) {
	// Legacy `isolated-vm` module. The host callback and native module are globals which the virtual
	// modules re-export.
	const { default: ivm } = await import('isolated-vm');
	const { module: pathfinderModule } = await import('@xxscreeps/pathfinder/legacy-vm');
	const isolate = new ivm.Isolate();
	const context = await isolate.createContext();
	const instance = await pathfinderModule.create(context);
	await Promise.all([
		context.global.set('@xxscreeps/pathfinder', instance.derefInto()),
		context.global.set('matrices', new ivm.ExternalCopy(matrices).copyInto()),
		context.global.set('update', new ivm.Callback(updateJson)),
	]);
	const modules = new Map<string, Promise<ivm.Module>>();
	const urls = new Map<ivm.Module, string>();
	const load = (url: string) => getOrSet(modules, url, async () => {
		const source = await function() {
			switch (url) {
				case 'xxscreeps:hook': return 'export const update = globalThis.update;';
				case 'xxscreeps:pathfinder': return "export const { loadTerrain, path, search, version } = globalThis['@xxscreeps/pathfinder'];";
				default: return sourceText(url);
			}
		}();
		const module = await isolate.compileModule(source, { filename: url });
		urls.set(module, url);
		return module;
	});
	const module = await isolate.compileModule(entrySource);
	await module.instantiate(context, async (specifier, referrer) => load(await resolver(specifier, urls.get(referrer))));
	const start = process.hrtime();
	await module.evaluate();
	report(start);

} else {
	// nodejs module
	const start = process.hrtime();
	dispatch(result => updateJson(JSON.stringify(result)));
	report(start);
}
