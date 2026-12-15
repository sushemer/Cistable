import fs from 'node:fs/promises';
import path from 'node:path';
import {Workbook, SpreadsheetFile} from '@oai/artifact-tool';

const [input, output] = process.argv.slice(2);
if(!input || !output) throw new Error('Uso: node crear_excel.mjs datos.json informe.xlsx');
const data = JSON.parse(await fs.readFile(input,'utf8'));
const book=Workbook.create(), font='Helvetica Neue';
const primary='#233B50', secondary='#336B87';
const col=n=>{let s='';while(n){n--;s=String.fromCharCode(65+n%26)+s;n=Math.floor(n/26)}return s};
const safe=v=>typeof v==='string' && v.startsWith('=') ? "'"+v : v;
function create(name,title,width=8){
  const s=book.worksheets.add(name);s.showGridLines=false;
  s.getRange(`A1:${col(width)}20`).format.font={name:font,size:10,bold:false,color:'#202830'};
  s.getRange(`A1:${col(width)}20`).format.verticalAlignment='center';
  s.getRange(`B2:${col(width)}2`).format.borders={bottom:{style:'thin',color:'#D8E1E8'}};
  s.getRange('B2').values=[[title]];s.getRange('B2').format.font={name:font,size:14,bold:true,color:primary};
  s.getRange('B3').values=[[name]];s.getRange('B3').format.font.color='#65717D';
  s.getRange(`B1:${col(width)}20`).format.columnWidth=21;
  s.getRange('A1:A20').format.columnWidth=2.83203125;
  return s;
}
function header(s,range){s.getRange(range).format={fill:'#F2F2F2',font:{name:font,size:10,bold:true},horizontalAlignment:'center',verticalAlignment:'center',wrapText:true};s.getRange(range).format.rowHeight=28;}
const summary=create('Resumen','Resultados de la sesión',13);
const charts=create('Graficas','GPS, velocidad, LTR e inclinación',15);
const maps=new Map();
for(const table of data.tables){
  const time=table.headers.find(h=>h==='rear_rx_us'||h==='rear_read_us'||h==='rear_us');
  const offset=time?3:2, count=table.rows.length, last=5+count;
  const s=create(table.sheet,`Registro: ${table.sheet}`,Math.max(8,table.headers.length+offset-1));
  s.getRange('F3').values=[[`Fuente: ${table.file}`]];
  if(!table.present || !table.headers.length){s.getRange('B5').values=[['Archivo no disponible']];maps.set(table.sheet,{...table,s,count,last,offset,time,columns:{}});continue;}
  const labels=time?['tiempo_trasero_s',...table.headers]:table.headers;
  s.getRange(`B5:${col(labels.length+1)}5`).values=[labels];header(s,`B5:${col(labels.length+1)}5`);
  const columns=Object.fromEntries(table.headers.map((h,i)=>[h,col(i+offset)]));
  if(count){
    const rows=table.rows.map(row=>table.headers.map(h=>{
      const v=row[h];
      if(h==='rmc_utc' && typeof v==='string'){const d=new Date(v);return Number.isFinite(d.getTime())?d:v;}
      return safe(v);
    }));
    s.getRangeByIndexes(5,offset-1,count,table.headers.length).values=rows;
    s.getRange(`B6:${col(labels.length+1)}${last}`).format.font={name:font,size:10,bold:false,color:'#202830'};
    s.getRange(`B6:${col(labels.length+1)}${last}`).format.rowHeight=14;
    s.getRange(`B6:${col(labels.length+1)}${last}`).format.horizontalAlignment='right';
    if(time){s.getRange('B6').formulas=[[`=${columns[time]}6/1000000`]];if(count>1)s.getRange(`B6:B${last}`).fillDown();s.getRange(`B6:B${last}`).setNumberFormat('0.0');}
    for(const h of table.headers){
      if(h==='rmc_utc')s.getRange(`${columns[h]}6:${columns[h]}${last}`).setNumberFormat('yyyy-mm-dd hh:mm:ss');
      else if(/_deg$/.test(h))s.getRange(`${columns[h]}6:${columns[h]}${last}`).setNumberFormat('0.000000');
      else if(/_kmh$|ltr|_ms2|_pct/.test(h))s.getRange(`${columns[h]}6:${columns[h]}${last}`).setNumberFormat('0.000');
    }
    s.freezePanes.freezeRows(5);s.freezePanes.freezeColumns(time?2:1);
  }
  if(table.sheet==='Sesion'&&columns.build)s.getRange(`${columns.build}1:${columns.build}20`).format.columnWidth=38;
  maps.set(table.sheet,{...table,s,count,last,offset,time,columns});
}
const routeSegments=[...new Set(data.route.map(p=>p.segment))];
// Limita las series de la leyenda; con muchos cortes conserva todos los puntos en una serie.
const separateRouteSeries=routeSegments.length>0 && routeSegments.length<=12;
const route=create('Recorrido','Fixes GPS distintos por tramo',13+(separateRouteSeries?routeSegments.length:0));
route.getRange('B5:K5').values=[['Tramo','Tiempo trasero (s)','UTC del RMC','Latitud (°)','Longitud (°)','Velocidad GPS (km/h)','Δt mismo tramo (s)','Distancia observada (m)','Fila de GPS','Salto espacial']];
header(route,'B5:K5');
route.getRange('L5:M5').values=[['Este local (m)','Norte local (m)']];header(route,'L5:M5');
if(separateRouteSeries){
 route.getRange(`N5:${col(13+routeSegments.length)}5`).values=[routeSegments.map(n=>`Tramo ${n}`)];
 header(route,`N5:${col(13+routeSegments.length)}5`);
}
const gps=maps.get('GPS');
function ref(table,field,row){return `'${table.sheet}'!${table.columns[field]}${row}`;}
function range(table,field){return table?.columns[field]&&table.count ? `'${table.sheet}'!${table.columns[field]}6:${table.columns[field]}${table.last}` : null;}
for(let i=0;i<data.route.length;i++){
  const p=data.route[i],r=i+6, source=p.source_row;
  route.getRange(`B${r}:K${r}`).values=[[p.segment,null,null,null,null,null,null,null,source,p.spatial_jump?1:0]];
  route.getRange(`C${r}:G${r}`).formulas=[[
    `=${ref(gps,'rear_rx_us',source)}/1000000`,
    `=IF(${ref(gps,'rmc_utc',source)}="","",${ref(gps,'rmc_utc',source)})`,
    `=${ref(gps,'latitude_deg',source)}`,`=${ref(gps,'longitude_deg',source)}`,
    `=IF(COUNT(${ref(gps,'raw_speed_kmh',source)})=0,"",${ref(gps,'raw_speed_kmh',source)})`
  ]];
  // Plano local aproximado, con origen en el primer fix. No cambia latitud/longitud originales.
  route.getRange(`L${r}:M${r}`).formulas=[[
    `=6371000*RADIANS(F${r}-$F$6)*COS(RADIANS($E$6))`,
    `=6371000*RADIANS(E${r}-$E$6)`
  ]];
  if(separateRouteSeries){
    // Las demás series quedan realmente vacías, evitando ceros artificiales en la gráfica.
    route.getRange(`${col(14+routeSegments.indexOf(p.segment))}${r}`).formulas=[[`=E${r}`]];
  }
  if(i){
    route.getRange(`H${r}`).formulas=[[`=IF(B${r}=B${r-1},C${r}-C${r-1},"")`]];
    route.getRange(`I${r}`).formulas=[[`=IF(B${r}=B${r-1},12742000*ASIN(SQRT(MIN(1,SIN(RADIANS(E${r}-E${r-1})/2)^2+COS(RADIANS(E${r-1}))*COS(RADIANS(E${r}))*SIN(RADIANS(F${r}-F${r-1})/2)^2))),"")`]];
  }
}
const routeLast=Math.max(6,data.route.length+5);
route.getRange(`B6:K${routeLast}`).format.font={name:font,size:10,bold:false,color:'#202830'};route.getRange(`B6:K${routeLast}`).format.rowHeight=14;
for(const [c,w]of Object.entries({B:9,C:18,D:25,E:14,F:14,G:18,H:18,I:20,J:12,K:16}))route.getRange(`${c}1:${c}20`).format.columnWidth=w;
route.getRange(`C6:K${routeLast}`).format.horizontalAlignment='right';
route.getRange(`D6:D${routeLast}`).setNumberFormat('yyyy-mm-dd hh:mm:ss');
route.getRange(`E6:F${routeLast}`).setNumberFormat('0.000000');route.getRange(`G6:I${routeLast}`).setNumberFormat('0.0');
route.getRange(`L6:${col(13+(separateRouteSeries?routeSegments.length:0))}${routeLast}`).format.font={name:font,size:10,bold:false,color:'#202830'};
route.getRange(`L6:${col(13+(separateRouteSeries?routeSegments.length:0))}${routeLast}`).format.horizontalAlignment='right';
route.getRange(`L6:M${routeLast}`).setNumberFormat('0.0');
if(separateRouteSeries)route.getRange(`N6:${col(13+routeSegments.length)}${routeLast}`).setNumberFormat('0.000000');
route.freezePanes.freezeRows(5);route.freezePanes.freezeColumns(2);
const result=maps.get('Resultados'), system=maps.get('Sistema'), water=maps.get('Agua');
const metrics=[];
const metric=(label,formula,note='')=>metrics.push({label,formula,note});
const numbers=(table,field)=>range(table,field);
const aggregate=(table,field,fn)=>{const r=numbers(table,field);return r?`=IF(COUNT(${r})=0,"Sin datos",${fn}(${r}))`:null};
const t=result?.count?`'Resultados'!B6:B${result.last}`:null;
metric('Duración del registro (s)',t?`=MAX(${t})-MIN(${t})`:null,'Entre primera y última recepción trasera');
metric('Snapshots del Master',result?.count?`=COUNT(${range(result,'rear_rx_us')})`:null,'Objetivo de firmware: 10 Hz');
const quality=range(gps,'validation_state');
metric('Snapshots GPS válidos (%)',quality?`=IFERROR(COUNTIF(${quality},3)/COUNT(${quality}),"n.a.")`:null,'Proporción de snapshots, no de fixes distintos');
metric('Fixes distintos del recorrido',`=COUNT(Recorrido!E6:E${routeLast})`,'Solo coordenadas con GPS válido');
metric('Distancia observada (m)',data.route.some((p,i)=>i>0&&p.segment===data.route[i-1].segment)?`=SUM(Recorrido!I6:I${routeLast})`:null,'Suma entre fixes del mismo tramo. Excluye cortes');
metric('Velocidad máxima utilizada (km/h)',aggregate(result,'speed_kmh','MAX'),'Las velocidades desconocidas quedan vacías');
metric('LTR absoluto máximo',aggregate(result,'ltr_abs','MAX'),'Resultado del modelo registrado');
metric('Snapshots con peligro',range(result,'risk')?`=COUNTIF(${range(result,'risk')},2)`:null,'Clasificación del firmware, no un ensayo físico validado');
metric('Snapshots con precaución',range(result,'risk')?`=COUNTIF(${range(result,'risk')},1)`:null);
metric('Snapshots con datos parciales',range(result,'risk')?`=COUNTIF(${range(result,'risk')},3)`:null);
for(const [field,label] of [['front_calibration','Referencia frontal lista (s)'],['rear_calibration','Referencia trasera lista (s)']]){
 const r=range(result,field);metric(label,r?`=IFERROR(INDEX(${t},MATCH(2,${r},0))-MIN(${t}),"Sin datos")`:null,'Desde la primera muestra del archivo');
}
const dropFields=['dropped_master','dropped_rear','dropped_water'];
metric('Descartes acumulados de cola',system?.count&&dropFields.every(f=>system.columns[f])?`=SUM(${dropFields.map(f=>ref(system,f,system.last)).join(',')})`:null,'Contadores desde arranque, al último diagnóstico');
metric('Pico de cola (registros)',aggregate(system,'queue_peak','MAX'),'Capacidad configurada: 128 registros');
const fixed=range(water,'assumed_pct');
metric('Agua utilizada (%)',fixed?`=IF(COUNT(${fixed})=0,"No indicada",MAX(${fixed}))`:null,'Dato simulado: 100% fijo, sin sensor');
summary.getRange('B5:D5').values=[['Métrica','Resultado','Interpretación']];header(summary,'B5:D5');
summary.getRange('B1:B28').format.columnWidth=43;summary.getRange('C1:C28').format.columnWidth=17;
summary.getRange('D1:D28').format.columnWidth=59;summary.getRange('E1:E28').format.columnWidth=3;
summary.getRange('F1:M28').format.columnWidth=7;
summary.getRange('B6:D20').format.font={name:font,size:10,bold:false,color:'#202830'};
for(const [i,m]of metrics.entries()){
 const r=i+6;summary.getRange(`B${r}:D${r}`).values=[[m.label,m.formula?null:'Sin datos',m.note]];
 if(m.formula)summary.getRange(`C${r}`).formulas=[[m.formula]];
 summary.getRange(`B${r}:D${r}`).format.rowHeight=14;
}
summary.getRange(`C6:C${metrics.length+5}`).format.horizontalAlignment='right';
summary.getRange('C8').setNumberFormat('0.0%');summary.getRange('C6').setNumberFormat('0.0');
summary.getRange('C10:C12').setNumberFormat('0.000');
summary.getRange('B25').values=[['Estado de la fuente']];summary.getRange('B25').format.font={name:font,size:10,bold:true};
summary.getRange('B26:D26').values=[['Sesión',data.session,'Una carpeta SD corresponde a una sesión']];
const demo=data.tables.some(t=>t.sheet==='Sesion'&&t.rows.some(r=>String(r.build).includes('DEMO')));
summary.getRange('F5:M5').values=[['Origen de los datos',null,null,null,null,null,null,null]];
summary.getRange('F6:M7').merge();summary.getRange('F6').values=[[demo?'EJEMPLO CON DATOS SIMULADOS. No corresponde a un recorrido real.':'Registros de la sesión indicada.']];
summary.getRange('F6:M7').format={wrapText:true,font:{name:font,size:10,bold:true,color:demo?'#9C5D12':primary},verticalAlignment:'center'};
summary.getRange('F10:M11').merge();summary.getRange('F10').values=[['GPS y calidad: hoja GPS. Posiciones únicas y tramos: Recorrido. Gráficas nativas: Graficas.']];summary.getRange('F10:M11').format.wrapText=true;
summary.getRange('F14:M16').merge();summary.getRange('F14').values=[['Sin GPS válido no se inventa velocidad ni ruta. Las ausencias quedan vacías. El origen del agua al 100% se conserva en Agua.']];summary.getRange('F14:M16').format.wrapText=true;
summary.getRange('F19:M22').merge();summary.getRange('F19').values=[[data.warnings.length?data.warnings.join('\n'):'Se leyó el registro único de la sesión.']];summary.getRange('F19:M22').format.wrapText=true;
charts.getRange('B1:O83').format.columnWidth=10;
charts.getRange('B5').values=[['Tiempo horizontal: segundos desde el arranque del nodo trasero.']];
function chart(fields,title,unit,top,table=result){
 if(!table?.count || fields.some(f=>!table.columns[f]))return;
 const ranges=[table.s.getRange(`B5:B${table.last}`),...fields.map(f=>table.s.getRange(`${table.columns[f]}5:${table.columns[f]}${table.last}`))];
 const c=charts.charts.add('line',ranges);c.title=title;c.setPosition(`B${top}`,`O${top+13}`);
 c.titleTextStyle.typeface=font;c.titleTextStyle.fontSize=16;
 c.legend={position:'top',textStyle:{typeface:font,fontSize:13.333333}};
 c.hasLegend=fields.length>1;
 c.xAxis={axisType:'textAxis',textStyle:{typeface:font,fontSize:13.333333},tickLabelInterval:Math.max(1,Math.ceil(table.count/8))};
 c.yAxis={numberFormatCode:'0.0',numberFormatSourceLinked:false,textStyle:{typeface:font,fontSize:13.333333}};
 c.yAxis.title.text=unit;
 c.axes.categoryAxis.majorGridlines.format.line.color='#FFFFFF';
 c.axes.valueAxis.majorGridlines.format.line.color='#E6E6E6';
 for(const [i,series]of c.series.items.entries()){
   series.line=table===gps?{fill:i===0?'#A05C43':primary,style:i===0?'dashed':'solid',width:i===0?1.5:2.4}:
     {fill:[primary,secondary,'#A05C43'][i%3],style:i===2?'dashed':'solid',width:2};
 }
}
if(gps?.count && gps.columns.raw_speed_kmh && gps.columns.used_speed_kmh){
 chart(['raw_speed_kmh','used_speed_kmh'],'GPS: velocidad sin filtrar y utilizada','km/h',7,gps);
 charts.getRange('B6').values=[['raw_speed_kmh: GPS sin filtrar, puede estar vencida. used_speed_kmh: velocidad utilizada; vacía si no es utilizable.']];
 charts.getRange('B6:O6').format.font={name:font,size:10,bold:false,color:'#65717D'};
}else chart(['speed_kmh'],'Velocidad utilizada','km/h',7);
chart(['ltr_static','ltr_dynamic','ltr_predicted'],'LTR estático, dinámico y predicho','LTR',23);
chart(['front_roll_deg','rear_roll_deg'],'Inclinación frontal y trasera','Grados',39);
if(data.route.length){
 // Una serie por tramo permite unir lecturas consecutivas sin atravesar cortes GPS.
 const yColumns=separateRouteSeries?routeSegments.map((_,i)=>col(14+i)):['E'];
 const c=charts.charts.add('scatter',[route.getRange(`F5:F${routeLast}`),...yColumns.map(c=>route.getRange(`${c}5:${c}${routeLast}`))]);
 c.title='Recorrido GPS';c.setPosition('B55','O80');
 c.titleTextStyle.typeface=font;c.titleTextStyle.fontSize=16;c.hasLegend=separateRouteSeries;
 c.legend={position:'top',textStyle:{typeface:font,fontSize:13.333333}};
 c.xAxis={numberFormatCode:'0.000000',numberFormatSourceLinked:false,textStyle:{typeface:font,fontSize:13.333333}};
 c.yAxis={numberFormatCode:'0.000000',numberFormatSourceLinked:false,textStyle:{typeface:font,fontSize:13.333333}};
 let minLongitude=Infinity,maxLongitude=-Infinity;
 for(const p of data.route){minLongitude=Math.min(minLongitude,p.longitude_deg);maxLongitude=Math.max(maxLongitude,p.longitude_deg)}
 const longitudeStep=(maxLongitude-minLongitude)/5;
 if(longitudeStep>0){
   const scale=10**Math.floor(Math.log10(longitudeStep));
   c.xAxis={majorUnit:Math.max(0.000001,[1,2,5,10].find(n=>n*scale>=longitudeStep)*scale)};
 }
 c.xAxis.title.text='Longitud (grados)';c.yAxis.title.text='Latitud (grados)';
 c.axes.categoryAxis.majorGridlines.format.line.color='#FFFFFF';
 c.axes.valueAxis.majorGridlines.format.line.color='#E6E6E6';
 for(const [i,series] of c.series.items.entries()){
   const color=[primary,'#A05C43','#445E59','#677AB5'][i%4];series.fill=color;
   if(separateRouteSeries)series.line={fill:color,style:'solid',width:2};
 }
 charts.getRange('B82').values=[[separateRouteSeries?
   'Longitud y latitud de posiciones válidas. Las líneas unen lecturas del mismo tramo; los cortes GPS quedan separados.':
   'Longitud y latitud de posiciones válidas. Con más de 12 tramos se muestran puntos, sin unir cortes GPS.']];
}else charts.getRange('B57').values=[['Sin posiciones GPS válidas: no se generó un recorrido.']];
charts.getRange('B54:O83').format.font={name:font,size:10,bold:false,color:'#202830'};
book.recalculate();
await fs.mkdir(path.dirname(output),{recursive:true});
const workbookFile=await SpreadsheetFile.exportXlsx(book);await workbookFile.save(output);
console.log('Excel generado: '+output);
