import hashlib,json,os,shlex,shutil,subprocess,sys
from inert_inputs import selected
from prepare_dependencies import METADATA, THERMAL_CORE, verify_public
from pathlib import Path
r=Path(__file__).resolve().parents[1];out=Path(sys.argv[1]).absolute()
assert not any(p.is_symlink() for p in (out,*out.parents)), 'Symlink GUI output unsupported'
assert out!=r and out not in r.parents and out!=Path(sys.argv[2]).parent, 'Unsafe GUI output root'
marker=out/'.thermal_gui_build.json';owner={'source':str(r),'build':str(out),'schema':1}
if out.exists() and any(out.iterdir()):assert marker.is_file() and json.loads(marker.read_text())==owner,'Unowned GUI output root'
else:out.mkdir(parents=True,exist_ok=True);marker.write_text(json.dumps(owner)+'\n')
w=Path(os.environ.get('CONDUCT_DEPS_DIR', r/'build/dependencies')).resolve()
verify_public(w)
shared=w/'shared'
dep=shared
# Renderer archives and generated files belong to the viewer build directory.
vulkan=out/'vulkan-inputs'
for module in ('vk_renderer','vk_runtime'):
    if not (vulkan/module).exists():
        shutil.copytree(shared/module,vulkan/module)
    pinned={p.relative_to(shared/module):p.read_bytes() for p in (shared/module).rglob('*') if p.is_file()}
    sources={p.relative_to(vulkan/module):p.read_bytes() for p in (vulkan/module).rglob('*')
             if p.is_file() and 'build' not in p.relative_to(vulkan/module).parts}
    assert sources==pinned, f'Pinned renderer input drift: {module}'
subprocess.run(['make','-C',str(vulkan/'vk_renderer'),'all','SHADER_MODE=prebuilt','CC='+os.environ.get('HOST_CC','/usr/bin/clang')],check=True,env={k:v for k,v in os.environ.items() if k not in ('MAKEFLAGS','MFLAGS','MAKELEVEL')})
archives=[vulkan/'vk_renderer/build/lib/libvkrenderer.a',vulkan/'vk_runtime/build/lib/libvkruntime.a']

sources=[r/p for p in ['src/desktop/main.c','src/ui/report_view.c','src/inspection/report_attachment.c','src/desktop/dialogs.m','src/ui/shell.c','src/ui/preset_browser.c','src/desktop/compact_test.c','src/ui/input.c','src/ui/view.c','src/ui/heated_view.c','src/ui/study_view.c','src/ui/study_import_view.c','src/desktop/heated_test.c','src/desktop/study_test.c','src/workbench/session.c','src/experiment/participant.c','src/experiment/store.c','src/experiment/checkpoint.c','src/experiment/durable.c','src/app/material_experiment.c']]
gas,host,physics_headers,physics_inputs,provenance=selected(r,w)
sources += [r/f'src/assembly/{name}.c' for name in ('study','heated','scenario','session','persistence','command','transport','control_profile','cycle','handoff','json_exact')]+[shared/'shape/external/cjson/cJSON.c',r/'src/ui/assembly_editor.c',r/'src/ui/assembly_view.c',r/'src/desktop/assembly_test.c']
sources += gas+host+[r/'src/workbench/coupled.c',r/'src/ui/coupled_view.c',r/'src/desktop/coupled_test.c']
sources += list((THERMAL_CORE/'src').glob('*.c'))+[shared/f'core/core_sim/src/{name}.c' for name in ('core_sim_time','core_sim_schedule','core_sim_exchange')]
sources += sorted((dep/'kit/kit_render/src').glob('*.c'))+[r/'src/ui/paint.c']
sources += [f for folder in ['kit/kit_ui','kit/kit_viz','kit/kit_graph_timeseries','core/core_base','core/core_font','core/core_theme'] for f in (dep/folder/'src').glob('*.c') if f.name not in ('kit_render_external_text.c','kit_render_native_font.c')]
physics=w/'kinetic'
includes=[vulkan/'vk_renderer/include',vulkan/'vk_runtime/include',shared/'shape/external/cjson',physics/'include',physics/'src/tools',r/'src/coupling',r/'include',r/'src',Path(sys.argv[2]),THERMAL_CORE/'include',shared/'core/core_sim/include']+[dep/folder/'include' for folder in ['kit/kit_render','kit/kit_ui','kit/kit_viz','kit/kit_graph_timeseries','core/core_base','core/core_font','core/core_theme']]
flags=['-DTHERMAL_REPORT_TOOL=\"'+str(r/'tools/receiver_report_attachment.py')+'\"','-DTHERMAL_STUDY_TOOL="'+str(r/'tools/heated_study.py')+'"','-DTHERMAL_STUDY_NATIVE="'+str(Path(sys.argv[2]).parent/'bin/thermal_assembly_agent')+'"','-DTHERMAL_STUDY_STRUCTURAL="'+''+'"','-DTHERMAL_HEATED_PYTHON=\"'+sys.executable+'\"','-DTHERMAL_HEATED_TOOL=\"'+str(r/'tools/heated_member.py')+'\"','-DTHERMAL_HEATED_DEMO=\"'+''+'\"','-std=c11','-O2','-ffp-contract=off','-DTHERMAL_INERT_PROVENANCE=\"'+provenance+'\"','-Wall','-Wextra','-Werror','-Wno-deprecated-declarations','-DKIT_RENDER_ENABLE_VK_BACKEND=1','-DVK_USE_PLATFORM_METAL_EXT','-DTHERMAL_RENDERER_ROOT=\"'+str(vulkan/'vk_renderer')+'\"','-DTHERMAL_GUI_FONT="'+str(dep/'assets/fonts/Lato-Regular.ttf')+'"']+['-I'+str(p) for p in includes]+shlex.split(subprocess.check_output(['pkg-config','--cflags','sdl2','SDL2_ttf','vulkan'],text=True))
flags+=['-include',str(r/'src/runtime/portable_paths.h')]
if os.environ.get('THERMAL_SANITIZE'):flags+=['-O1','-fsanitize=address,undefined','-fno-omit-frame-pointer']
extra=[r/'tools/receiver_report_attachment.py',*list((r/'tools/receiver_history').glob('*.py')),r/'config/semantic_engine_baseline.json',r/'scripts/engine_identity.py',r/'Makefile',Path(sys.argv[2])/'thermal_sim_version.h',Path(sys.argv[2]).parent/'bin/thermal_assembly_agent',r/'tools/esp_import.py',r/'tools/electrical_identity.py',r/'tools/heated_study.py',r/'tools/heated_member.py',r/'tools/electrical_heat.py',shared/'shape/external/cjson/cJSON.h',r/'scripts/inert_inputs.py']+physics_headers+list((THERMAL_CORE/'include').glob('*.h'))+list((shared/'core/core_sim/include').glob('*.h'))+[Path(sys.argv[2])/'thermal_sim_engine.h',Path(__file__)]
inputs={str(p.resolve()):hashlib.sha256(p.read_bytes()).hexdigest() for p in extra+sources+list((r/'src').rglob('*.h'))+list((r/'include').rglob('*.h'))+[f for f in dep.rglob('*') if f.is_file()]}
inputs.update(physics_inputs)
inputs.update({str(p):hashlib.sha256(p.read_bytes()).hexdigest() for p in vulkan.rglob('*') if p.is_file() and ('build' not in p.relative_to(vulkan).parts or p in archives)})
objects=[]
for i,source in enumerate(sources):
 obj=out/f'{i}.o';subprocess.run([os.environ.get('HOST_CC','/usr/bin/clang'),*flags,*(['-fobjc-arc'] if source.suffix=='.m' else []),'-c',str(source),'-o',str(obj)],check=True);objects.append(str(obj))
binary=out/'thermal_sim_gui';libs=shlex.split(subprocess.check_output(['pkg-config','--libs','sdl2','SDL2_ttf','vulkan'],text=True))
subprocess.run([os.environ.get('HOST_CC','/usr/bin/clang'),*objects,*map(str,archives),*libs,'-framework','Cocoa','-framework','Metal','-framework','QuartzCore','-framework','CoreText','-framework','CoreGraphics','-lm',*(['-fsanitize=address,undefined'] if os.environ.get('THERMAL_SANITIZE') else []),'-o',str(binary)],check=True)
assert all(hashlib.sha256(Path(p).read_bytes()).hexdigest()==h for p,h in inputs.items()),'GUI inputs changed while building'
(out/'gui_identity.json').write_text(json.dumps({'inputs':inputs,'flags':flags,'binary_sha256':hashlib.sha256(binary.read_bytes()).hexdigest(),'source':str(r),'profile':'source','coupled_provenance':provenance,'shared_pin':METADATA['dependencies']['fabric']['commit']},indent=2)+'\n')
print('PASS shared Vulkan GUI build with verified immutable inputs')
