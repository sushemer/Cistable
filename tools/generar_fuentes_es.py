"""Genera únicamente los caracteres españoles; ASCII y símbolos usan LVGL como respaldo."""
import argparse
from pathlib import Path
import re
import subprocess

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--converter',type=Path,required=True,help='Ruta a lv_font_conv.js, versión 1.5.3')
    parser.add_argument('--node',default='node')
    args=parser.parse_args()
    root=Path(__file__).resolve().parents[1]
    font=root/'firmware/MasterEsp/managed_components/lvgl__lvgl/scripts/built_in_font/Montserrat-Medium.ttf'
    output=root/'firmware/MasterEsp/main/modules/display/fonts'
    output.mkdir(parents=True,exist_ok=True)
    for size,line_height,baseline in [(20,22,4),(36,40,7)]:
        name=f'cisterna_font_es_{size}'
        path=output/(name+'.c')
        subprocess.run([args.node,str(args.converter.resolve()),'--size',str(size),'--bpp','4',
            '--format','lvgl','--lv-include','lvgl.h','--font',str(font),'--symbols','¡¿ÁÉÍÓÚÜÑáéíóúüñ',
            '--no-compress','--lv-fallback',f'lv_font_montserrat_{size}',
            '--lv-font-name',name,'-o',str(path)],check=True)
        source=path.read_text(encoding='utf8')
        # Mismo renglón y línea base que la fuente Montserrat de respaldo.
        source=re.sub(r'\.line_height\s*=\s*\d+',f'.line_height = {line_height}',source)
        source=re.sub(r'\.base_line\s*=\s*\d+',f'.base_line = {baseline}',source)
        source=source.replace(str(root),'REPO').replace(str(args.converter.resolve()),'lv_font_conv.js')
        path.write_text(source,encoding='utf8')
        print(path.relative_to(root).as_posix())

if __name__=='__main__':main()
