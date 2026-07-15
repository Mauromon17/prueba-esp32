import { neon } from '@neondatabase/serverless';

export default async function handler(req, res) {
  const sql = neon(process.env.DATABASE_URL);

  if (req.method === 'POST') {
    const body = req.body;

    // --- Evento de válvula (nuevo formato) ---
    // Se reconoce porque trae el campo "valvula". Guarda la apertura completa:
    // qué válvula, cuánto estuvo abierta y cuánto líquido se estima que liberó.
    if (body && body.valvula !== undefined) {
      const { sensor_id, valvula, valvula_bit, duracion_ms, litros, caudal_lpm } = body;
      await sql`
        INSERT INTO eventos_valvula
          (sensor_id, valvula, valvula_bit, duracion_ms, litros, caudal_lpm)
        VALUES
          (${sensor_id}, ${valvula}, ${valvula_bit ?? null},
           ${duracion_ms ?? null}, ${litros ?? null}, ${caudal_lpm ?? null})
      `;
      return res.status(200).json({ ok: true });
    }

    // --- Lectura genérica (formato anterior: registros crudos) ---
    const { sensor_id, valor, valores, reg_inicio } = body;
    await sql`
      INSERT INTO lecturas (sensor_id, valor, valores, reg_inicio)
      VALUES (
        ${sensor_id},
        ${valor},
        ${valores ? JSON.stringify(valores) : null},
        ${reg_inicio ?? null}
      )
    `;
    return res.status(200).json({ ok: true });
  }

  if (req.method === 'GET') {
    // ?tipo=eventos  -> devuelve los eventos de válvula (aperturas).
    // (por defecto)  -> devuelve las lecturas crudas, como antes.
    if (req.query.tipo === 'eventos') {
      const eventos = await sql`
        SELECT * FROM eventos_valvula ORDER BY timestamp DESC LIMIT 100
      `;
      return res.status(200).json(eventos);
    }

    const datos = await sql`SELECT * FROM lecturas ORDER BY timestamp DESC LIMIT 50`;
    return res.status(200).json(datos);
  }

  res.status(405).json({ error: 'Método no permitido' });
}
