# Registro de decisiones técnicas

Documenta aquí decisiones que afecten a más de un módulo: cambios de protocolo,
selección de sensores, asignación de pines, arquitectura, umbrales o
compatibilidad de firmware. No registres una propuesta como decisión aprobada
hasta que haya sido revisada.

## Formato recomendado

Para cada decisión, crea un archivo Markdown con un nombre descriptivo y
completa esta plantilla:

```markdown
# ADR-NNN: Título breve

- Estado: propuesta | aceptada | rechazada | sustituida
- Fecha: AAAA-MM-DD
- Responsables:

## Contexto
Problema, restricciones y componentes afectados.

## Alternativas
Opciones consideradas y sus consecuencias.

## Decisión
Opción elegida y condiciones de aplicación.

## Verificación
Pruebas necesarias, resultados y documentos/código que deben actualizarse.
```

Al sustituir una decisión aceptada, conserva el registro anterior y enlaza el
nuevo documento; así se mantiene la trazabilidad del diseño.
