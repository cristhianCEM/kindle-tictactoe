# Kindle 3 en Raya (Tic-Tac-Toe) — Portrait E-Ink Edition

Juego nativo de **3 en Raya (Tic-Tac-Toe)** en **C (C11)** para Kindle con jailbreak moderno (**firmware ≥ 5.16.3**, `armhf` hard-float, compatible con Scriptlets / Universal Hotfix / Jobman / kTerm).

Reutiliza la arquitectura gráfica portrait de alta resolución de `kindle-sudoku`: tipografía vectorial anti-aliased (**Roboto** embebida con `stb_truetype`), refrescos parciales e-ink mediante **FBInk**, espera basada en `poll()` y compilación estática con `zig cc`.

---

## Características principales

- **Modo Normal (Clásico 3×3)**:
  - Reglas tradicionales con detección de victoria en filas, columnas y diagonales o empate al llenar las 9 casillas.
  - Línea ganadora resaltada con halo de alto contraste.
- **Modo Infinito (Cola FIFO de 3 fichas)**:
  - Cada jugador puede tener **máximo 3 fichas** activas en el tablero.
  - Al colocar una 4.ª ficha, la **ficha más antigua desaparece primero** antes de comprobar victoria.
  - Indicadores claros para e-ink (funcionan tanto en `GL16` como en `DU` B/N):
    - Insignia de edad en la esquina (`1` más antigua, `2`, `3` más reciente).
    - Contorno punteado, tono atenuado y etiqueta **`SALE`** en la ficha que desaparecerá en el siguiente turno.
    - Marca sutil **`salió`** en la casilla que acaba de quedar libre.
- **Multijugador Local (2 Jugadores)**:
  - Juega en el mismo Kindle (`J1 · X` vs `J2 · O`) tanto en modo **Normal** como en **Infinito**.
  - Opción para elegir quién empieza (`X siempre`, `O siempre` o `Alternar`).
- **4 Niveles de IA (disponibles en Normal e Infinito)**:
  - **Fácil** (`•○○○`): movimientos aleatorios (raramente toma victoria obvia).
  - **Normal** (`••○○`): toma victorias inmediatas y bloquea con frecuencia.
  - **Difícil** (`•••○`): búsqueda táctica y horquillas, retador pero vencible.
  - **Extremo** (`••••`): **Minimax con poda Alfa-Beta** invencible en Normal y búsqueda de 9 plies con detección de ciclos y evaluación consciente de fichas por desaparecer en Infinito.
- **Botón `PISTA`**, **`DESH.`** (deshacer exacto con historial de colas FIFO), **`NUEVA`** y **`LIMPIAR` (`GC16`)**.
- **Panel de Configuración Rápida Kindle (`sk_quick`)**:
  - Accesible desde el **botón de engranaje** junto a `MENÚ`, deslizando hacia abajo desde el borde superior o desde `AJUSTES` (brillo, luz cálida, tema `Claro`/`Oscuro`, modo avión y limpieza `GC16`).
- **Modos de refresco e-ink**:
  - **`GL16`** (por defecto): 16 niveles de gris suaves (*aspecto papel*).
  - **`DU4 (4g)`**: 4 tonos de gris contrastados (en Kindles MTK como Paperwhite 5, donde la waveform `7` no está cargada, usa `WFM_GL16_FAST` con cuantización de 4 niveles).
  - **`DU (B/N)`**: blanco y negro puro con trama ordenada Bayer `4×4` para máxima velocidad.
- **Marcadores independientes y auto-guardado atómico** en `/mnt/us/games/kindle-tictactoe/.kindle_tictactoe_save`.
- **Siempre en modo portrait**: adaptable a cualquier Kindle (`600×800`, `1072×1448`, `1236×1648`, `1860×2480`), con rotación `180°` opcional.

---

## Instalación en tu Kindle

1. Compila y empaqueta:
   ```powershell
   python build.py package
   ```
2. Copia el contenido de `dist/` a la raíz del almacenamiento visible del Kindle (`/mnt/us/`):
   - `dist/documents/TicTacToe.sh` → `/mnt/us/documents/TicTacToe.sh` (único elemento en Biblioteca)
   - `dist/games/kindle-tictactoe/` → `/mnt/us/games/kindle-tictactoe/`
3. Ábrelo desde la **Biblioteca** (tocando **3 en Raya**) o desde **kTerm**:
   ```sh
   sh /mnt/us/games/kindle-tictactoe/kterm_run.sh
   ```

---

## Compilación y pruebas en PC

```powershell
# Pruebas unitarias + previsualizaciones PNG (600x800, 1072x1448, 1236x1648, 1860x2480)
python build.py test

# Solo binario estático ARMv7hf para Kindle
python build.py kindle

# Generar portada/ícono y empaquetar dist/
python build.py package

# Release completa (tests + package + .zip)
python build.py release
```

---

## Licencia, IA y exención de responsabilidad

- **Licencia:** distribuido bajo **[GNU GPL-3.0-or-later](LICENSE)** (enlazado estáticamente con `FBInk`). La fuente **Roboto** está bajo **[Apache-2.0](assets/fonts/LICENSE-Apache-2.0.txt)** (ver [NOTICE.txt](assets/fonts/NOTICE.txt)).
- **Uso de IA:** este proyecto fue generado y documentado con asistencia de **Inteligencia Artificial (IA)**.
- **Sin garantía / uso bajo tu propio riesgo:** se entrega **"tal cual" (*AS IS*)**, sin garantías ni responsabilidad por daños, pérdida de datos o fallos en el dispositivo. Lee el aviso completo en [DISCLAIMER.md](DISCLAIMER.md).
- **Marcas registradas:** proyecto independiente sin afiliación ni respaldo de Amazon. *Kindle* es una marca registrada de Amazon.com, Inc.
