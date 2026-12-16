"""Completa cachés numéricas de gráficas GPS desde sus rangos reales del XLSX.

No cambia celdas ni fórmulas. Evita cachés vacías en visores y conserva huecos
de velocidad como ausencias. El recorrido usa rangos compactos por tramo.
"""
import argparse
import math
import os
from pathlib import Path
import posixpath
import re
import tempfile
import xml.etree.ElementTree as ET
import zipfile

MAIN='http://schemas.openxmlformats.org/spreadsheetml/2006/main'
CHART='http://schemas.openxmlformats.org/drawingml/2006/chart'
DRAW='http://schemas.openxmlformats.org/drawingml/2006/main'
REL='http://schemas.openxmlformats.org/officeDocument/2006/relationships'
NS={'m':MAIN,'c':CHART,'a':DRAW}
ET.register_namespace('c',CHART)
ET.register_namespace('a',DRAW)
ET.register_namespace('r',REL)

def parse_reference(text):
    match=re.fullmatch(r"=?'([^']+)'!\$?([A-Z]+)\$?(\d+):\$?([A-Z]+)\$?(\d+)",text or '')
    if not match:raise ValueError('Referencia GPS no compatible: '+str(text))
    sheet,col,first,end_col,last=match.groups();first=int(first);last=int(last)
    if col!=end_col or first>last:raise ValueError('Rango GPS inválido')
    return sheet,col,first,last

def complete(path):
    path=Path(path).resolve(strict=True)
    with zipfile.ZipFile(path) as archive:
        parts={p:archive.read(p) for p in archive.namelist()}
        infos=archive.infolist()
    relations={r.attrib['Id']:r.attrib['Target'] for r in ET.fromstring(parts['xl/_rels/workbook.xml.rels'])}
    sheets={}
    for sheet in ET.fromstring(parts['xl/workbook.xml']).find(f'{{{MAIN}}}sheets'):
        target=relations[sheet.attrib[f'{{{REL}}}id']]
        name=target.lstrip('/') if target.startswith('/') else posixpath.normpath('xl/'+target)
        cells={}
        for cell in ET.fromstring(parts[name]).findall('.//m:c',NS):
            v=cell.find('m:v',NS)
            if cell.attrib.get('t') not in (None,'n') or v is None or not v.text:continue
            try:number=float(v.text)
            except ValueError:continue
            if math.isfinite(number):cells[cell.attrib['r']]=v.text
        sheets[sheet.attrib['name']]=cells

    updated=[];ranges=0
    for name,content in list(parts.items()):
        if not re.search(r'/charts/chart\d+\.xml$',name):continue
        tree=ET.fromstring(content)
        title=''.join(t.text or '' for t in tree.findall('.//c:title//a:t',NS))
        if 'GPS' not in title:continue
        segment_lines=[]
        for series in tree.findall('.//c:scatterChart/c:ser',NS):
            xf=series.find('c:xVal/c:numRef/c:f',NS);yf=series.find('c:yVal/c:numRef/c:f',NS)
            if xf is None or yf is None:raise ValueError('La serie GPS necesita referencias X/Y')
            xs,xc,xfirst,xlast=parse_reference(xf.text)
            ys,yc,yfirst,ylast=parse_reference(yf.text)
            segment_lines.append(ys=='Recorrido' and yc not in {'E','M'})
            if xs!=ys or xfirst!=yfirst or xlast!=ylast:raise ValueError('Rangos GPS iniciales desalineados')
            valid=[r for r in range(yfirst,ylast+1) if f'{yc}{r}' in sheets[ys]]
            if not valid or valid!=list(range(valid[0],valid[-1]+1)):
                raise ValueError('El tramo GPS debe tener puntos consecutivos, sin huecos interiores')
            if any(f'{xc}{r}' not in sheets[xs] for r in valid):raise ValueError('Falta una coordenada X')
            first,last=valid[0],valid[-1]
            xf.text=f"'{xs}'!${xc}${first}:${xc}${last}"
            yf.text=f"'{ys}'!${yc}${first}:${yc}${last}"
        scatter=tree.find('.//c:scatterChart',NS)
        if scatter is not None:
            style=scatter.find('c:scatterStyle',NS)
            if style is None:
                style=ET.Element(f'{{{CHART}}}scatterStyle');scatter.insert(0,style)
            style.set('val','lineMarker' if segment_lines and all(segment_lines) else 'marker')
        for reference in tree.findall('.//c:numRef',NS):
            f=reference.find('c:f',NS)
            if f is None:continue
            sheet,col,first,last=parse_reference(f.text)
            if sheet not in sheets:raise ValueError('Hoja GPS ausente')
            previous=reference.find('c:numCache',NS)
            code='General'
            if previous is not None:
                fmt=previous.find('c:formatCode',NS)
                if fmt is not None:code=fmt.text or code
                reference.remove(previous)
            cache=ET.Element(f'{{{CHART}}}numCache')
            ET.SubElement(cache,f'{{{CHART}}}formatCode').text=code
            ET.SubElement(cache,f'{{{CHART}}}ptCount',val=str(last-first+1))
            for index,row in enumerate(range(first,last+1)):
                number=sheets[sheet].get(f'{col}{row}')
                if number is None:continue # Ausencia real; un cero numérico sí se conserva.
                pt=ET.SubElement(cache,f'{{{CHART}}}pt',idx=str(index))
                ET.SubElement(pt,f'{{{CHART}}}v').text=number
            reference.insert(list(reference).index(f)+1,cache);ranges+=1
        chart=tree.find('c:chart',NS)
        if chart is not None:
            blanks=chart.find('c:dispBlanksAs',NS)
            if blanks is None:
                blanks=ET.Element(f'{{{CHART}}}dispBlanksAs')
                index=next((i for i,n in enumerate(chart) if n.tag in
                    (f'{{{CHART}}}showDLblsOverMax',f'{{{CHART}}}extLst')),len(chart))
                chart.insert(index,blanks)
            blanks.set('val','gap')
        parts[name]=ET.tostring(tree,encoding='utf-8',xml_declaration=True)
        updated.append(name)
    if not updated:return {'graficas':0,'rangos':0}
    handle,temporary=tempfile.mkstemp(prefix=path.stem+'_gps_',suffix='.xlsx',dir=path.parent)
    os.close(handle)
    temporary=Path(temporary)
    try:
        with zipfile.ZipFile(temporary,'w') as archive:
            for info in infos:archive.writestr(info,parts[info.filename])
        with zipfile.ZipFile(temporary) as archive:
            if archive.testzip() is not None:raise ValueError('XLSX incompleto')
        os.replace(temporary,path)
    finally:
        if temporary.exists():temporary.unlink()
    return {'graficas':len(updated),'rangos':ranges}

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('workbook',type=Path)
    args=parser.parse_args()
    print('Cachés GPS completadas:',complete(args.workbook))
