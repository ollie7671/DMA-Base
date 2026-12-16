#!/usr/bin/env python3
"""Package compiled Windows tests without local configuration or vendor DLLs."""
import argparse, hashlib, json, shutil, subprocess, tempfile, zipfile
from pathlib import Path

root=Path(__file__).resolve().parent.parent
parser=argparse.ArgumentParser()
parser.add_argument('--binaries', required=True, type=Path)
parser.add_argument('--output', required=True, type=Path)
parser.add_argument('--build-label', default='Windows MSVC build; see CI run for runtime tests')
parser.add_argument('--guided-demo', action='store_true', help='Package only the synthetic guided capture demo and documentation')
a=parser.parse_args()
binaries=a.binaries.resolve();output=a.output.resolve()
if not (binaries/'GojiWare.exe').is_file(): raise SystemExit('Missing GojiWare.exe')
revision=subprocess.check_output(['git','rev-parse','HEAD'],cwd=root,text=True).strip()
with tempfile.TemporaryDirectory() as tmp:
    stage=Path(tmp)/'GojiWare-Windows';stage.mkdir()
    for name in ('GojiWare','GojiTest','test_target_tests','aim_demo','aim_tests','visuals_tests','baseline_demo','esp_window','dma_probe','offset_scout','abcurves_demo','baseline_tests','settings_tests','diagnostics_tests','camera_alignment_tests','guided_capture_tests','abcurves_tests','abcurves_loader_tests','abcurves_math_tests','makcu_contract_tests'):
        if a.guided_demo and name not in ('GojiWare','guided_capture_tests'): continue
        source=binaries/(name+'.exe')
        if source.exists(): shutil.copy2(source,stage/source.name)
    shutil.copytree(root/'profiles',stage/'profiles')
    shutil.copytree(root/'assets',stage/'assets')
    if a.guided_demo:
        (stage/'docs').mkdir()
        shutil.copy2(root/'docs/GUIDED-CAPTURE.md',stage/'docs/GUIDED-CAPTURE.md')
    else: shutil.copytree(root/'docs',stage/'docs')
    shutil.copy2(root/'LICENSE',stage/'LICENSE.txt')
    shutil.copy2(root/('docs/GUIDED-CAPTURE.md' if a.guided_demo else 'README.md'),stage/'README.md')
    shutil.copy2(root/'RUN-DEMO.cmd',stage/'RUN-DEMO.cmd')
    if (root/'RUN-PREVIEW.cmd').is_file(): shutil.copy2(root/'RUN-PREVIEW.cmd',stage/'RUN-PREVIEW.cmd')
    shutil.copytree(root/'vendor/abcurves/models',stage/'models')
    licenses=stage/'licenses';licenses.mkdir()
    for source,name in [(root/'vendor/imgui/LICENSE.txt','ImGui.txt'),(root/'vendor/JSON-LICENSE.txt','JSON.txt'),(root/'vendor/abcurves/LICENSE','ABCurves.txt'),(root/'vendor/abcurves/DATASET_LICENSE.md','ABCurves-dataset-notice.md'),(root/'assets/Inter-OFL.txt','Inter-OFL.txt'),(root/'assets/Exo2-OFL.txt','Exo2-OFL.txt')]:
        if not source.is_file(): raise SystemExit(f'Missing dependency license: {source}')
        shutil.copy2(source,licenses/name)
    (stage/'BUILD-INFO.json').write_text(json.dumps({'version':'0.5.14','source_revision':revision,'source_url':'https://github.com/ollie7671/DMA-Base','build':a.build_label,'hardware_tested':False,'guided_capture_mode':'synthetic demo only'},indent=2)+'\n')
    hashes={str(p.relative_to(stage)).replace('\\','/'):hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(stage.rglob('*')) if p.is_file()}
    (stage/'SHA256SUMS.json').write_text(json.dumps(hashes,indent=2)+'\n')
    output.parent.mkdir(parents=True,exist_ok=True)
    with zipfile.ZipFile(output,'w',zipfile.ZIP_DEFLATED) as z:
        for p in sorted(stage.rglob('*')):
            if p.is_file():z.write(p,p.relative_to(stage.parent))
with zipfile.ZipFile(output) as z:
    if z.testzip() is not None: raise SystemExit('Archive failed CRC check')
print(f'Created {output} ({output.stat().st_size} bytes) from {revision}')
