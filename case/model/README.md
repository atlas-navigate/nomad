# The editable 3D model

The text source of NOMAD's case and of every part inside it. The STL, 3MF and STEP files in `case/` were made from it.

| File | What it is |
|---|---|
| `*.part.txt` | One part each. The sizes to measure on your own parts are marked MEASURE |
| `main.asm.txt` | How the parts fit together |
| `build_it.tab.txt` | The build steps, with the route of every wire |
| `try_it.tab.txt` | The interactive demo of the finished phone |
| `design.json`, `manifest.txt` | Settings |

These files are for Claude's 3D Builds. To open the shape in another CAD program, use [nomad_assembly.step](../nomad_assembly.step).

If you change a size here, the files in `case/` don't follow by themselves: export them again. Nobody has built or tested this. Have someone qualified check the design before you use it.
