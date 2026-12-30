// Revisa la lista de piezas que manda un jugador antes de pasarla a los demás: termina en el motor
// del juego de otras personas, así que sólo se aceptan accesorios de vehículo con rutas del juego.
import { inflateSync } from 'node:zlib';

const MAX_TEXT = 0x8000; // el mismo límite que usa el motor al descomprimir

/** Devuelve el motivo del rechazo, o null si la lista es aceptable. */
export function rejectLoadout(data: Buffer): string | null {
  let text: string;
  try { text = inflateSync(data, { maxOutputLength: MAX_TEXT }).toString('utf8'); } catch { return 'no se pudo descomprimir'; }
  if (!/^\s*SiiNunit\s*\{/.test(text)) return 'no es una lista SII';
  if (/@include|\0/.test(text)) return 'contenido no permitido';
  const units = [...text.matchAll(/^\s*(\w+)\s*:\s*[\w.]+\s*\{/gm)].map(m => m[1]!);
  if (units.length === 0 || units.length > 300) return `${units.length} piezas`;
  const other = units.find(u => !/^vehicle_(\w+_)?accessory$/.test(u));
  if (other) return `pieza de tipo ${other}`;
  const paths = [...text.matchAll(/^\s*data_path\s*:\s*"?([^"\r\n]*)"?\s*$/gm)].map(m => m[1]!);
  if (paths.length !== units.length) return `${paths.length} rutas para ${units.length} piezas`;
  const bad = paths.find(p => !/^\/def\/vehicle\/[\w./-]+\.sii$/.test(p) || p.includes('..'));
  return bad === undefined ? null : `ruta ${bad.slice(0, 80)}`;
}
