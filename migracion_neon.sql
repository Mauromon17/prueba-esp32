-- ============================================================
-- Migración para guardar los registros del PLC (WS7020R)
-- Ejecutar en Neon: Console -> SQL Editor -> pegar y Run
-- ============================================================

-- Añade dos columnas a la tabla existente:
--   valores     -> array JSON con TODOS los registros leídos del PLC (ej. [12, 0, 340, ...])
--   reg_inicio  -> dirección D del primer registro del array (ej. 100 = D100)
-- IF NOT EXISTS hace que sea seguro correrlo más de una vez.

ALTER TABLE lecturas ADD COLUMN IF NOT EXISTS valores    JSONB;
ALTER TABLE lecturas ADD COLUMN IF NOT EXISTS reg_inicio INTEGER;

-- ============================================================
-- Tabla de EVENTOS DE VÁLVULA (aperturas monitoreadas)
-- Cada fila = una apertura completa de una válvula (abrió y cerró):
--   valvula      -> nombre legible de la válvula
--   valvula_bit  -> nº de bit en el registro D del PLC
--   duracion_ms  -> cuánto estuvo abierta, en milisegundos
--   litros       -> líquido estimado liberado (caudal × tiempo)
--   caudal_lpm   -> caudal usado para el cálculo (L/min)
-- ============================================================

CREATE TABLE IF NOT EXISTS eventos_valvula (
  id          SERIAL PRIMARY KEY,
  sensor_id   TEXT,
  valvula     TEXT,
  valvula_bit INTEGER,
  duracion_ms BIGINT,
  litros      REAL,
  caudal_lpm  REAL,
  timestamp   TIMESTAMPTZ DEFAULT now()
);

-- (Opcional) Ver los últimos eventos:
--   SELECT valvula, duracion_ms, litros, timestamp
--   FROM eventos_valvula ORDER BY timestamp DESC LIMIT 20;

-- (Opcional) Total de litros por válvula:
--   SELECT valvula, COUNT(*) AS aperturas, ROUND(SUM(litros)::numeric, 2) AS litros_totales
--   FROM eventos_valvula GROUP BY valvula ORDER BY litros_totales DESC;

-- (Opcional) Ver la estructura resultante de la tabla:
--   SELECT column_name, data_type
--   FROM information_schema.columns
--   WHERE table_name = 'lecturas';

-- (Opcional) Consultar las últimas lecturas ya con el array del PLC:
--   SELECT id, sensor_id, valor, reg_inicio, valores, timestamp
--   FROM lecturas
--   ORDER BY timestamp DESC
--   LIMIT 20;
