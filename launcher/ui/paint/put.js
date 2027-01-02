// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// "Put it on my car" and saving.
import { dds } from './engine/bake.js'; import { forNet } from './engine/netexport.js'; import { baseWords } from './base.js'; import { io } from './io.js'; import { kept, worn } from './versions.js';
export async function keep(P, view = 'three') {      // saves the design as it is now
  const d = P.H.doc, preview = new Uint8Array(await (await P.shot(560, 315, { view })).arrayBuffer()); const file = await P.file(preview), undo = await P.H.pack(50); await kept(P, { id: d.id, file, preview }); await io.save({ id: d.id, name: d.name, car: P.name, type: P.type, file, undo, preview }); return d.id; }
export async function putOn(P, { pads = [0], tell = () => 0 } = {}) {      // -> { number }.  tell(0..1) for the plate
  await keep(P); tell(.1); const d = P.H.doc, words = await baseWords(P), r = await P.baker.bake(d, { res: 4096 }); tell(.7); const net = await forNet(P.baker, d, P.type); tell(.85); const look = net.look;
  worn(P); return io.put({ doc: d.id, name: d.name, car: P.name, type: P.type, words, look, pads, colour: dds(4096, r.colour), finish: dds(2048, r.finish), cdz: net.file }); }
