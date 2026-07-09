import { neon } from '@neondatabase/serverless';

export default async function handler(req, res) {
  const sql = neon(process.env.DATABASE_URL);

  if (req.method === 'POST') {
    const { sensor_id, valor } = req.body;
    await sql`INSERT INTO lecturas (sensor_id, valor) VALUES (${sensor_id}, ${valor})`;
    return res.status(200).json({ ok: true });
  }

  if (req.method === 'GET') {
    const datos = await sql`SELECT * FROM lecturas ORDER BY timestamp DESC LIMIT 50`;
    return res.status(200).json(datos);
  }

  res.status(405).json({ error: 'Método no permitido' });
}
