# Build Conduct 0.1.2

Use an Apple Silicon Mac with the Xcode command-line tools, Make, Python 3.12 or newer, and
curl. The viewer also needs pkg-config, SDL2, SDL2_ttf, a Vulkan loader, and
MoltenVK. Install the Khronos validation layer to enable Vulkan validation.

From the extracted `thermal_sim` directory, download the two pinned public
source archives and prepare verified build inputs.

```sh
out="$(mktemp -d /private/tmp/conduct-build.XXXXXXXX)"
curl -fL https://codeload.github.com/calebsv19/cosm-fabriC/tar.gz/23c94f30ecd22733a96c8ab7476755c407cd31f7 -o "$out/fabric.tar.gz"
curl -fL https://codeload.github.com/calebsv19/cosm-kinetiC/tar.gz/22f34ad7d111ae3758a4aa992fd030650f6d5a80 -o "$out/kinetic.tar.gz"
python3 -B scripts/prepare_dependencies.py --fabric "$out/fabric.tar.gz" \
  --kinetic "$out/kinetic.tar.gz" --output "$out/deps"
make DEPS_DIR="$out/deps" BUILD_DIR="$out/backend" test run-headless-smoke test-assembly test-thin-wall
make DEPS_DIR="$out/deps" BUILD_DIR="$out/backend" test-inert test-coupled
make DEPS_DIR="$out/deps" BUILD_DIR="$out/backend" GUI_BUILD_DIR="$out/viewer" gui-build
mkdir -m 700 "$out/runtime"
THERMAL_CONTROL_RUNTIME_ROOT="$out/runtime" "$out/viewer/thermal_sim_gui"
```

The dependency tool checks the selected source files against [SOURCE.json](../SOURCE.json).
The snapshot includes the four C files, five headers, and version marker required
from `core_thermal` 0.3.4, together with their license, notice, and hashes.

If your Vulkan installation requires an explicit driver, set `VK_DRIVER_FILES`
to its MoltenVK ICD JSON. Set `VK_LAYER_PATH` to the directory containing the
Khronos layer manifest and `THERMAL_UI_VALIDATION=1` to request validation.

Run the native viewer self-test with a new output directory for each scale.
From a graphical macOS session with a Retina display, omit `THERMAL_LOW_DPI` for
the Retina run.

```sh
mkdir "$out/viewer-check-1x" "$out/viewer-check-retina"
THERMAL_LOW_DPI=1 "$out/viewer/thermal_sim_gui" --self-test "$out/viewer-check-1x"
"$out/viewer/thermal_sim_gui" --self-test "$out/viewer-check-retina"
```

The standalone viewer includes the thermal presets, layered assembly and coupled
gas and solid workflows, study editing, and opening a supplied frozen receiver
report. The receiver-report demo library and precomputed heated-member demos
are outside the source snapshot.

Heated-member mechanical runs and paired studies require a compatible Struct
executable and its `ss4` and `ss9` Python modules. Set `CONDUCT_STRUCT_TOOLS` to
the directory containing both modules and `THERMAL_STUDY_STRUCTURAL` to the
executable for desktop use. The optional Make tests accept the executable as
`STRUCTURAL_NATIVE` and require fresh result output. Electrical import accepts
a separately supplied ESP export.
