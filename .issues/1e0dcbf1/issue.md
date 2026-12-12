Passing a filename (e.g. dpaint.exe KingTut.ilbm) loads it at startup; image shown in colour via CMAP.

Current state: main->SrcMain->DPInit argc/argv exists but argv[1..3] mean format/depth/flags only; filename ignored. Workbench loadAFile path (dpinit.c:176, prism.c:272 LoadPic->LoadPicNamed->GetMaskBM->ReadIFF) is the existing loader. Colour dies at display: SetRGB4/LoadRGB4 no-ops (cuts.c), PresentWindow expands plane 0 only as B/W.

KingTut.ilbm: FORM ILBM, BMHD 320x200 nPlanes=5 compression=1 (ByteRun1), CMAP 32 entries, CAMG 0x11000 (not EHB/HAM). Fits LORES default fmt0/deep5 exactly.

Plan: (1) filename arg detection in DPInit generated-copy patch (src untouched pattern as paintw), set loadAFile/picname like Workbench path, chdir semantics via picpath; (2) palette store in cuts.c (SetRGB4/GetRGB4/LoadRGB4, nibble 0-15); (3) PresentWindow expand all planes via palette, hash over all planes+palette (PortablePresentAll skip must see palette-only changes); (4) suites + probes + manual colour check.

Watch: picname[31] truncates long Windows paths - chdir to file dir + basename, or generated static buffer. EHB (CAMG 0x80) not in this file; flat 32 first, EHB option later if image looks wrong.