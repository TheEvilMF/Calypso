/* The page CREDITS. The parts of others are those whose license text lies in the package's folder licenses\: who brings one in, or
   takes one out, changes its line here too. */
const PARTS = [      // name, what for, who made it, license; a fifth word: only when this file came along (state.ships, Bridge.cs)
  ['ps3recomp', 'runs the game on Windows', 'Ned Heller and contributors', 'MIT'],
  ['Real-ESRGAN, ncnn', 'Evil HD', 'Xintao Wang, nihui, Tencent', 'BSD 3-Clause, MIT'],
  ['FidelityFX Super Resolution 1', 'sharper at low resolutions', 'AMD', 'MIT'],
  ['SMAA', 'smooth edges', 'Jorge Jimenez and others', 'MIT'],
  ['NVAPI', 'NVIDIA Reflex', 'NVIDIA', 'MIT'],
  ['envytools', 'the PS3\u2019s picture memory', 'Marcelina Ko\u015bcielnicka', 'MIT'],
  ['NVIDIA DLSS', 'calm edges on GeForce RTX', '\u00a9 NVIDIA Corporation. NVIDIA RTX\u2122', 'NVIDIA RTX SDKs License', 'dlss'],
  ['ReShade', 'DLSS 5', 'Patrick Mours', 'BSD 3-Clause', 'dlss5'],
  ['RenoDX, its DLSS 5 add-on', 'DLSS 5', 'Carlos Lopez Jr., Yukikaze20170315 and contributors', 'MIT', 'dlss5'],
  ['AMD FSR', 'calm edges on every card', '\u00a9 Advanced Micro Devices, Inc.', 'AMD\u2019s license', 'fsr'],
  ['Intel XeSS', 'calm edges, best on Intel', '\u00a9 2025 Intel Corporation', 'Intel Simplified Software', 'xess'],
  ['ATRAC3 decoder', 'the game\u2019s sound', 'FFmpeg, PPSSPP', 'LGPL 2.1'],
  ['Five fonts', 'text in the paint shop', 'The Anton, Bebas Neue and Rubik Filtered Project Authors, Open Window', 'SIL OFL 1.1'],
  ['stb', 'pictures and letters', 'Sean Barrett', 'MIT'],
  ['Python, PyCryptodome', 'the setup', 'Python Software Foundation, Helder Eijs and others', 'PSF, BSD 2-Clause'],
  ['Rust', 'builds the game on your PC', 'The Rust Project', 'MIT, Apache 2.0'],
  ['LLVM', 'builds the game on your PC', 'The LLVM Project', 'Apache 2.0 with LLVM exceptions'],
  ['.NET, WebView2', 'this window', '.NET Foundation, Microsoft', 'MIT, BSD 3-Clause'],
  ['Visual C++', 'parts every program needs', 'Microsoft', 'Microsoft\u2019s terms'],
];
addPage('credits', {
  html: `<div class="page-title">Credits</div>
    <div class="credits">
      <div class="row head">Thanks to</div>
      <div class="row"><span class="l">Simon SAR</span><span class="by">Built another PC port of Twisted Metal and shared the work with us.</span></div>
      <div class="row head">Made by others</div>` +
      PARTS.map(([name, what, by, license, only]) => `<div class="row"${only ? ` data-ships="${only}" hidden` : ''}><span class="l">${esc(name)} <small>${esc(what)}</small></span><span class="by">${esc(by)}</span><span class="li">${esc(license)}</span></div>`).join('') +
    `</div>
    <div class="side"><div class="pic"></div>
      <h4>Twisted Metal</h4>
      <p>The game was made by Eat Sleep Play and published by Sony Computer Entertainment in 2012. You play it from your own disc.</p>
      <p class="note">Calypso is made by fans, the Calypso team, not by these companies.</p>
      <p class="note">It is free to play, and free mods are welcome. Copying, changing, sharing or selling it otherwise needs the team\u2019s written permission.</p>
      <p id="crLic" hidden><span class="lnk" data-act="open:licenses">All licenses</span></p>
    </div>`,
  draw() {
    $('#crLic').hidden = !(S.state && S.state.licenses);      // (only the package has the texts: tools/make_release.py)
    const ships = (S.state && S.state.ships) || [];
    for (const r of $$('#s-credits [data-ships]')) r.hidden = !ships.includes(r.dataset.ships);
    $('#s-credits .credits').classList.toggle('more', ships.length > 0);
  },
  input(a) { if (a !== 'ok' || !(S.state && S.state.licenses)) return false; openFolder('licenses'); return true; },
  legend: () => [...(S.state && S.state.licenses ? [['a', 'All licenses', 'ok']] : []), ['b', 'Back', 'back']],
});
