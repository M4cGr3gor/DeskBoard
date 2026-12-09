# DeskBoard

**Notas, calendario y widgets de cristal para el escritorio de Windows 11.** Un único `.exe` nativo en C++ (Win32, Direct2D y DirectWrite), sin instalador, sin frameworks y sin dependencias, que en reposo usa unos 2 MB de memoria y 0 % de CPU.

![DeskBoard en el escritorio: notas, calendario, próximo evento, reloj, fecha y monitor del sistema](docs/img/vista-general.png)

## Características

- **Notas pegadas al escritorio**, con fondo de cristal desenfocado y teñido. Quedan por debajo de las ventanas (se ven con Win+D o mostrando el escritorio), no salen en Alt+Tab ni en la barra de tareas y aparecen en todos los escritorios virtuales.
  - Dos tipos: texto de varias líneas o lista de tareas con casillas.
  - **Libretas:** al soltar una nota encima de otra se agrupan; las pestañas de color cambian de hoja o la separan.
  - Arrastrar con efecto fantasma, redimensionar, 16 colores, cortar/copiar/pegar y deshacer.
  - Recuerdan posición, tamaño y monitor. Si un monitor se desconecta, sus notas pasan al principal y vuelven solas al reconectarlo.
- **Calendario** de cristal con la semana empezando en lunes.
  - Eventos con hora opcional, descripción y recordatorios de 1, 2 o 3 días antes, que llegan como notificaciones de Windows.
  - **Eventos de varios días:** arrastra de un día a otro (o Mayús+clic) para marcar una franja y pulsa «+ Evento». Se ven como una barra continua bajo los días que ocupan.
  - Panel del día, lista de todos los eventos, cancelar y reactivar eventos, y borrarlos (con confirmación) desde la lista o el editor.
  - **Importa invitaciones a reuniones** (Teams, Outlook, Google Calendar…) arrastrando un `.ics` o un correo `.eml`, o con doble clic en un `.ics`. Convierte las zonas horarias, entiende las reuniones periódicas y reconoce si una invitación actualiza o cancela una reunión ya importada.
- **Widgets** al estilo Rainmeter, todos opcionales:
  - **Reloj:** seis estilos, dos digitales y cuatro analógicos, en 12 o 24 h, con segundos y fondo opcionales.
  - **Fecha:** solo texto sobre el escritorio, en tres variantes.
  - **Monitor del sistema:** CPU, memoria, actividad del disco, espacio libre de las unidades que elijas, red (bajada y subida, cada una con su línea y su cifra) y volumen. Cuatro variantes: gráficas, barras, anillos y una línea. **No mide ni pinta mientras otra ventana lo tapa.** Opcional: los tres procesos que más CPU y memoria gastan (medidos cada 5 s), con un popup al pasar el ratón por uno (nombre completo, descripción, ruta, uso y PID).
  - **Próximo evento:** el siguiente evento del calendario (o los tres siguientes). Los eventos de hoy laten con un destello suave hasta que pulsas el widget, y con clic derecho sobre un evento se puede cancelar (queda tachado en el calendario).
  - Fuentes de Windows, fuentes propias (`.ttf`, `.otf` o `.zip`) y un catálogo de fuentes libres de Google Fonts que se pueden previsualizar e instalar sin permisos de administrador.
- **Alinear al arrastrar:** notas, calendario y widgets se alinean con los bordes de los demás y con el centro de la pantalla, en horizontal y en vertical.
- **Panel «Configuración»** con tinte y transparencia de notas y calendario, y las opciones de cada widget.
- **Icono en la bandeja:** doble clic crea una nota; con clic derecho, el menú (mostrar u ocultar cada elemento, iniciar con Windows, abrir `.ics` con DeskBoard…).

| Calendario con el panel del día | Configuración del reloj |
|---|---|
| ![Calendario con los eventos de un día](docs/img/calendario.png) | ![Panel de configuración, pestaña Reloj](docs/img/configuracion.png) |

## Consumo

Medido con el programa compilado en un Ryzen 9 9950X3D con Windows 11. Cada situación se midió 45 s, después de 10 s de reposo. «RAM privada» es lo que muestra el Administrador de tareas en la columna «Memoria».

| Situación | CPU (% de un núcleo) | RAM privada |
|---|---|---|
| Solo el icono de la bandeja | 0 | 1,5 MB |
| 1 nota | 0 | 2,1 MB |
| 12 notas | 0 | 2,3 MB |
| 1 nota + calendario + próximo evento | 0 | 2,2 MB |
| + reloj sin segundos | 0,03 | 2,3 MB |
| + reloj con segundos | 0,10 | 4,1 MB |
| + fecha con hora | 0 | 2,3 MB |
| + monitor cada 5 s / 2 s / 1 s | 0,20 / 0,34 / 0,75 | 4,4 / 5,0 / 5,1 MB |
| + monitor cada 1 s, tapado por otra ventana | 0,03 | 2,6 MB |
| Todo a la vista (reloj con segundos, fecha, monitor cada 1 s) | 0,79 | 6,3 MB |

Nada funciona con temporizadores periódicos salvo lo que tiene que actualizarse: el reloj, la fecha y el monitor.

## Instalación

1. Descarga `DeskBoard.exe` de la última [release](https://github.com/M4cGr3gor/DeskBoard/releases/latest).
2. Guárdalo en una carpeta fija, por ejemplo `C:\Program Files\DeskBoard`, y ábrelo con doble clic.
3. Si quieres que arranque con Windows, actívalo en el menú del icono de la bandeja («Iniciar con Windows»).

Requiere Windows 11 x64. El ejecutable no está firmado, así que la primera vez Windows SmartScreen puede pedir confirmación («Más información» → «Ejecutar de todas formas»).

Solo se ejecuta una instancia: si lo abres otra vez, la primera muestra todas las notas.

## Datos

| Qué | Dónde |
|---|---|
| Notas y ajustes | `%APPDATA%\DeskBoard\notas.json` (con copia `.bak`) |
| Eventos del calendario | `%APPDATA%\DeskBoard\eventos.json` (con copia `.bak`) |
| Errores de guardado (solo si los hay) | `%APPDATA%\DeskBoard\errores.log` |
| Iniciar con Windows | valor `DeskBoard` en `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` |
| Abrir archivos .ics con DeskBoard | `HKCU\Software\Classes\DeskBoard.ics` y `HKCU\Software\Classes\.ics\OpenWithProgids` |

El guardado es automático, un segundo después de cada cambio, y atómico: un archivo que no se puede leer se aparta (`.corrupt`) en lugar de borrarse.

`DeskBoard.exe --data=<carpeta>` usa otra carpeta de datos y no toca ni el inicio con Windows ni la asociación de `.ics`. Sirve para probar sin tocar tus notas.

## Compilar

Requisitos:

- Visual Studio Build Tools 2026 con la carga de trabajo de C++ (MSVC, que incluye CMake y Ninja);
- Windows SDK 10.0.26100 o posterior.

```bat
build.cmd          :: compila en Release -> build\DeskBoard.exe
build.cmd test     :: compila y ejecuta las pruebas unitarias
```

`build.cmd` busca las Build Tools en `C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools`; si están en otra ruta, cambia esa línea. La arquitectura del programa, las decisiones técnicas y las trampas conocidas están en [docs/ARQUITECTURA.md](docs/ARQUITECTURA.md).

## Licencia

[MIT](LICENSE)
