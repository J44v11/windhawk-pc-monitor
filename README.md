# Monitor del PC en la barra de tareas (mod de Windhawk)

Panel compacto en la barra de tareas, a la derecha del panel "AI Usage":

    CPU 12% · RAM 48% · GPU 20%
    ↓1,2 MB/s  ↑50 KB/s

Colores: verde (< 60 %), ámbar (< 85 %), rojo (≥ 85 %). Al pasar el ratón
se ve el detalle (modelo de CPU, GB de RAM, cada tarjeta gráfica con su
memoria, velocidad de red).

![Barra con temperaturas](docs/captura-barra-temperaturas.png)

Uso, RAM y red se leen de Windows. Las temperaturas (fase 2):
- **CPU**: LibreHardwareMonitor (con su controlador PawnIO), que arranca solo
  con Windows mediante la tarea "PC Monitor - LibreHardwareMonitor". Comparte
  los datos en `http://127.0.0.1:8085` y el cortafuegos bloquea ese puerto
  desde otros equipos. Sin internet.
- **GPU NVIDIA**: controlador de NVIDIA (nvml.dll), solo cuando la tarjeta ya
  está en uso, para no despertarla.

## Carpetas

- `mod/pc-monitor-taskbar.wh.cpp`: el mod (se pega en Windhawk).
- `tests/run-test.ps1`: comprueba que el mod compila y muestra en la consola
  lo que leería, sin tocar la barra de tareas.
- `config/LibreHardwareMonitor.config`: configuración de LibreHardwareMonitor
  (solo CPU, escondido, servidor solo local).
- `scripts/setup-lhm.ps1`: aplica esa configuración, crea la tarea de inicio y
  la regla del cortafuegos (como administrador).
- `scripts/uninstall-lhm.ps1`: deshace todo lo de la fase 2 y desinstala
  LibreHardwareMonitor y PawnIO (como administrador).
- `docs/`: capturas.

## Instalar

1. Windhawk → **Crear un nuevo mod** (botón "Create a new mod").
2. Borrar todo el texto de ejemplo y pegar el contenido de
   `mod/pc-monitor-taskbar.wh.cpp`.
3. **Compile mod** (o Ctrl+B) y después **Exit editing mode**.

## Ajustes (Windhawk → el mod → Settings)

Qué mostrar (CPU, RAM, GPU, red), intervalo en segundos, una o dos líneas,
tamaño de letra, posición (junto a AI Usage, izquierda, centro o derecha),
desplazamiento horizontal/vertical, ancho máximo y fondo oscuro.

## Desactivar o quitar

- **Desactivar**: Windhawk → pestaña de mods instalados → interruptor del mod
  "Monitor del PC en la barra de tareas" en apagado.
- **Quitar del todo**: en la misma tarjeta del mod → **Remove** (Eliminar).
- **Quitar las temperaturas (fase 2)**: clic derecho en
  `scripts\uninstall-lhm.ps1` → "Ejecutar con PowerShell" como administrador.
  Quita la tarea, la regla del cortafuegos,
  LibreHardwareMonitor y PawnIO.
- Después, la carpeta del proyecto se puede borrar.
