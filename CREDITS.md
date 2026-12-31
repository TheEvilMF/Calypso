# Credits

*Twisted Metal* (2012) was made by Eat Sleep Play and published by Sony Computer Entertainment. You play it from your own
disc. The models of the added cars are in the download, not in this source.

## Calypso itself

What the Calypso team made is under [Calypso's own licence](LICENSE) from version 1.1.8 on. Versions up to 1.1.7 stay under the
MIT licence. Everything below belongs to others and keeps the licence that is named there. In `ps3recomp` and `twistedmetal`
their code and ours stand side by side; `CALYPSO.txt` in each of the two says how to tell them apart.

## What Calypso stands on

| Who | What | Where | Licence |
|---|---|---|---|
| Ned Heller (sp00nznet) and contributors | ps3recomp: the translator, and what stands in for the PlayStation 3. Everybody who worked on it is named in `ps3recomp/CONTRIBUTORS.md` | `ps3recomp` | MIT, `ps3recomp/LICENSE` |
| Ned Heller (sp00nznet), Kurtisone, pclapida | twistedmetal: the port that Calypso started from | `twistedmetal` | MIT, `twistedmetal/LICENSE` |
| Simon SAR | built another PC port of the game and shared the work with us. From it: the decoder for the films' sound, most of the places where the game counts pictures instead of time, the smoothing of edges, most French and Spanish key hints, and many findings | `twistedmetal/src/tm_ac3.*`, `tm_rate.*`, `tm_prompts_tongues.h`, `twistedmetal/tools/rate_places.txt`, `ps3recomp/libs/video/rsx_live_draw.c` | with his permission |

Both folders hold our changed copies, not the originals.

## Parts of others in this source

| Part | What for | Who | Where | Licence |
|---|---|---|---|---|
| ATRAC3 decoder | the game's sound | FFmpeg, PPSSPP | `ps3recomp/third_party/at3_standalone` | LGPL 2.1, `COPYING.LGPLv2.1` there |
| SMAA | smooth edges | Jorge Jimenez and others | `ps3recomp/third_party/smaa` | MIT, `LICENSE.txt` there |
| FidelityFX Super Resolution 1 | sharper at low resolutions | AMD | `ps3recomp/libs/video/rsx_fsr1.h` | MIT, in the file |
| NVAPI | NVIDIA Reflex | NVIDIA | `ps3recomp/libs/video/rsx_reflex.h` | MIT, in the file |
| envytools | how the PS3's graphics chip keeps a picture | Marcelina Kościelnicka | `ps3recomp/libs/video/rsx_tiling.h` | MIT, in the file |
| stb_image, stb_image_write, stb_truetype | pictures and letters | Sean Barrett and others | `ps3recomp/libs/codec`, `ps3recomp/libs/font` | MIT or public domain, in the files |
| Anton, Bebas Neue, Metal Mania, Rubik Dirt, Rubik Distressed | text in the paint shop | their project authors | `launcher/ui/paint/fonts` | SIL OFL 1.1, `OFL.txt` there |

`tools/licenses/MIT-parts.txt` holds the MIT text and the names for the small parts once more.

## Parts that only the download has

Real-ESRGAN and ncnn (Evil HD), AMD FSR, Intel XeSS, NVIDIA DLSS (only for Windows, NVIDIA RTX SDKs License), Python, PyCryptodome, Rust, LLVM, .NET, WebView2 and the
Visual C++ runtime. The download carries the licence of each in its folder `licenses`.

For DLSS 5 the Windows version also carries ReShade and an add-on made with RenoDX. We built both from their public source:

| Part | Where it comes from | Licence |
|---|---|---|
| ReShade 6.9.1, without OpenGL, Vulkan, OpenVR and OpenXR | https://github.com/crosire/reshade | BSD 3-Clause, `tools/licenses/ReShade.txt` |
| RenoDX | https://github.com/clshortfuse/renodx | MIT, `tools/licenses/RenoDX.txt` |
| RenoDX DLSS Neural Rendering add-on v7.5.0-rc5, without its upload of reports and without keys of its own | https://github.com/Yukikaze20170315/RenoDX-DLSS5-Generic | MIT, `tools/licenses/RenoDX.txt` |

These are not official builds. Their authors have nothing to do with them or with Calypso, and the add-on is not made by NVIDIA.
The parts of others inside them are in `ReShade-third-party.txt` and `RenoDX-third-party.txt` beside those two. NVIDIA's file
`nvngx_dlssnr.dll` is not in the download.

The Linux version also carries Wine (Proton's), DXVK, vkd3d-proton, Electron with Chromium and FFmpeg, the Barlow letters and the
AppImage runtime. Who made them, where their source code is and under which licence they are: `tools/linux/Linux-parts.txt`.

## Thank you

To everybody who works on RPCS3, Mesa, envytools and the PS3 developer wiki. What they found out about the PlayStation 3
is why any of this is possible.
