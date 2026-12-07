# Arquitectura de DeskBoard

Explica cómo está organizado el código, por qué se tomaron las decisiones menos obvias y qué trampas hay. Casi todas se descubrieron midiendo, no suponiendo.

## Principios

- **Rendimiento ante todo:**
  - Memoria mínima. El objetivo es menos de 20 MB y la medida actual es de unos 8 MB con 12 notas, el calendario y 50 eventos.
  - **0 % de CPU en reposo:** sin temporizadores periódicos, sin animaciones y sin parpadeo del cursor. Los únicos temporizadores existen mientras hay algo pendiente: el guardado diferido (1 s), su reintento si falla (5 s) y el reintento del icono de la bandeja (2 s, solo al iniciar sesión). El calendario añade uno de un solo disparo al día, a medianoche, y solo si está visible.
  - Todo funciona por eventos de Windows.
- **Nativo y sin dependencias.** Win32, Direct2D por software, DirectWrite, DWM y WIC. CRT estático y un único `.exe`.
- **Interfaz en español.** El código también está comentado en español.

## Estructura

```
src/model/      Lógica pura, sin ventanas (se prueba en tests/)
  Model         Tipos (Page, Book, Placement, Settings, AppState) y operaciones: crear, agrupar,
                separar hojas, borrar, tareas, convertir texto <-> lista
  Json          Lector/escritor JSON mínimo (UTF-8 <-> UTF-16, \u, decimales redondeados)
  Serialize     AppState y EventStore <-> JSON; corrige valores imposibles al cargar
  Dates         Fechas sin horas (bisiestos, diferencias, cuadrícula que empieza en lunes, dd/mm/aaaa,
                ISO, meses en español) y horas hh:mm
  ClockFace     Reloj sin ventanas: textos de la hora (24 h / 12 h), fecha, ángulos de las agujas, ms hasta el
                siguiente tic y tamaños por estilo
  Widgets       Fecha (textos y tamaños), monitor (porcentajes, formatos, historial de 40 puntos), próximo
                evento (lista y cuándo cambia) y las fuentes elegibles (kFontChoices)
  Snap          "Alinear al arrastrar": desplazamiento que lleva un borde al mismo borde de otro rectángulo cercano,
                o el centro al centro del monitor entero (rcMonitor, donde queda centrado el fondo de pantalla)
  Events        Eventos del calendario, alta/edición/baja, eventos de un día y cálculo de los avisos
  Ics           Lector de iCalendar (RFC 5545): líneas plegadas, parámetros, escapes, VEVENT (y VTODO como evento:
                DTSTART o, si no, DUE), VTIMEZONE y VALARM
  IcsTime       Minutos UTC, desfase de una VTIMEZONE en una fecha, hora de pared -> UTC y próxima fecha de una
                serie (RRULE DAILY/WEEKLY/MONTHLY/YEARLY con INTERVAL, COUNT, UNTIL y BYDAY)
  Mime          Saca el text/calendar de un correo .eml (multiparte, base64, quoted-printable, windows-1252)
  Import        Invitación -> eventos en hora local (toImported) y qué hacer con ellos (planImport, importNotice)
  TextBuffer    Editor: cursor, selección, deshacer (máx. 100 pasos, tecleo y borrado agrupados),
                pares sustitutos (emojis) sin partir
src/platform/   Windows, sin interfaz propia
  Storage       %APPDATA%\DeskBoard, guardado atómico (tmp + ReplaceFileW + .bak), carga con respaldo,
                reintento si el archivo está bloqueado, errores.log; notas.json y eventos.json
  Clock         Fecha local y milisegundos hasta la próxima medianoche (+5 s)
  Monitors      Monitores con id estable (ruta de interfaz), DPI por monitor y resolvePlacement
                (monitor ausente -> principal sin olvidar el original; nunca fuera de pantalla)
  DesktopLayer  Pegado al escritorio (ver más abajo)
  Glass         Desenfoque accent + esquinas pequeñas de Windows 11 + sin marco del sistema
  Autostart     HKCU\...\Run (con nombre de valor configurable para las pruebas)
  TimeZones     Hora local de Windows y zonas por nombre: registro TZI (nombres de Windows) o icu.dll (IANA)
  FileAssoc     "Abrir con DeskBoard" para .ics en HKCU\Software\Classes (nombres configurables para las pruebas)
  SystemStats   CPU, memoria, actividad y espacio de C: y red (iphlpapi.dll cargada solo con el monitor)
  AudioVolume   Volumen con Core Audio: avisos de Windows, sin consultar (solo si el monitor lo muestra)
  Wallpaper     Copia reducida del fondo de pantalla (WIC) y color medio bajo una zona
src/ui/
  Theme.h       Constantes visuales (DIPs)
  NoteLayout    Layout y hit-test puros de una nota/libreta (probados)
  Renderer      Dibujo D2D por software sobre DIB de 32 bits (alfa premultiplicado)
  NoteWindow    Ventana de una libreta: entrada, edición, gestos, foco
  TabsWindow    Lo que sobresale de una libreta: hoja de detrás + pestañas (ver más abajo)
  DragController Arrastre con fantasma (mismo tamaño, recto) y silueta; alinear (App::snapOffset); agrupar al soltar
  SettingsWindow Ventana de Ajustes (tinte, transparencia)
  CalendarLayout Layout y hit-test puros del calendario, filas del panel del día, panel de evento y
                colocación de la cadena de paneles (probados)
  GlassWindow   Base de las ventanas de cristal del calendario: cristal, capa de escritorio, DPI, pintado
  CalendarWindow El calendario; dueño de sus paneles, que crea al abrirlos y destruye al cerrarlos
  WidgetWindow  Base de los widgets: ventana por capas en la capa del escritorio, mover (con alineación),
                redimensionar, menú, temporizador de un solo disparo y pausa si está tapado
  ClockWindow   El reloj (WidgetWindow); WidgetWindows: fecha, monitor del sistema y próximo evento
  ClockPainter  Dibujo de los seis estilos del reloj; WidgetPainters: fecha y monitor (también las miniaturas)
  Fonts         Fuentes instaladas de kFontChoices, cómo aplicarlas a un texto y las vistas previas del catálogo
                (archivo bajado cargado solo en DirectWrite con una colección propia; se borra al cerrar el panel)
  TipWindow     Popup junto al cursor (procesos del monitor): por capas, sin dueño, transparente al ratón;
                la ventana solo existe mientras se ve
  WidgetSettingsWindow Panel "Configuración" (pestañas Notas y calendario, Reloj, Fecha y Monitor; de cristal,
                ventana normal: título para arrastrar, botón en la barra de tareas, no se cierra al perder el foco)
  FontInstaller Instalar fuentes para el usuario (copia a %LOCALAPPDATA%\Microsoft\Windows\Fonts + HKCU\...\Fonts
                + AddFontResource + WM_FONTCHANGE) y descargar las del catálogo con WinHTTP en otro hilo; desde un .zip
                con el tar.exe de Windows
  DayPanel      Eventos de un día: lista, editar, eliminar con confirmación, "Añadir evento"
  EventPanel    Añadir o editar un evento; "Eliminar" (solo si ya existe) borra con un segundo clic ("¿Seguro?")
  AgendaPanel   Todos los eventos por día (en el hueco del panel del día); un clic en un evento abre su editor;
                papelera con "¿Eliminar? Sí / No" en la fila (confirmId_)
  TextField     Campo de texto sobre TextBuffer para los paneles (cursor fijo, sin parpadeo)
  EditMenu      Menú contextual Cortar / Copiar / Pegar de notas y paneles (se crea y destruye al usarlo)
src/app/
  App           Dueño del estado y de las ventanas, guardado diferido, monitores, acciones
  Tray          Icono y menú de la bandeja (las órdenes también llegan como WM_COMMAND)
  main.cpp      wWinMain
tests/          Arnés propio (testlib.h): TEST / CHECK / CHECK_EQ. 187 pruebas.
tools/make_icon.ps1  Genera res/deskboard.ico (DIB 16–64 px + PNG 256 px)
```

**Una nota suelta es una libreta de una sola hoja:** `Book` con un `Page`. Las posiciones se guardan en DIPs relativos al área de trabajo de su monitor. `Placement.w/h` es el tamaño de la hoja, no el de la ventana.

## Decisiones técnicas y trampas conocidas

### Compilación: dependencias de los `.h` (05-12-2026)

- `cl` está solo en español y escribe el prefijo de `/showIncludes` («Nota: inclusión del archivo:») con la página de códigos de la consola. CMake lo detectó en 850 y se compilaba en 65001: Ninja no reconocía el prefijo y **no veía ninguna dependencia de los `.h`**. Al añadir un campo a `MonitorSettings` quedaron objetos con la estructura vieja y el programa se colgaba al arrancar con datos reales (las pruebas pasaban). `build.cmd` fija `chcp 65001` y regenera `build` una vez (marca `build\utf8.ok`). Comprobado: tocar `Model.h` recompila 36 objetos.

### Pegado al escritorio (`DesktopLayer`)

- **Siempre al fondo:** `WM_WINDOWPOSCHANGING` fuerza la posición en los cambios de orden que no hace el propio programa.
  - Si se pulsa una nota, sube solo hasta justo encima de la nota más alta, nunca sobre una ventana normal.
- **Win+D** minimiza las apps y **sube la ventana del escritorio (Progman)** por encima de las notas. Un simple clic en el escritorio no la sube.
- **Trampa (Windows 11, build 26300, diciembre de 2026):** el aviso `EVENT_SYSTEM_FOREGROUND` del escritorio llega **antes** de que suba por encima de las notas, y Windows ya no envía `EVENT_OBJECT_REORDER` del escritorio. Por eso, cuando el escritorio pasa a primer plano (y al salir del modo escritorio), un temporizador de un solo uso vuelve a mirar hasta 8 veces cada 100 ms y se apaga solo. Sin esto, Win+D no subía las notas.
- `DesktopLayer::handle` solo reordena las ventanas pegadas al escritorio (`attach`). Una ventana de cristal que no lo está (la ventana "Reloj") queda donde la pone su dueño.
  - Para distinguir los dos casos hay ganchos `EVENT_SYSTEM_FOREGROUND` y `EVENT_OBJECT_REORDER`. Se entra en "modo escritorio" solo si Progman queda por encima de las notas.
  - En modo escritorio, las notas pasan a `HWND_TOPMOST`. `HWND_TOP` no funciona desde un proceso en segundo plano.
  - Al salir, se ponen primero `NOTOPMOST` y después `HWND_BOTTOM`, en cuanto Progman vuelve abajo. Así no parpadean.
- **`ImmDisableIME(-1)` al arrancar.** La ventana IME del hilo pertenece a la nota activa, y una ventana no puede quedar por encima de las suyas. Sin esto, la nota con el foco desaparecía con Win+D. El español no necesita IME: las teclas muertas funcionan igual.
- **`WS_EX_TOOLWINDOW`** para quedar fuera de Alt+Tab y Win+Tab. Así también se ven en todos los escritorios virtuales.
- **Nota nueva:** se muestra en topmost temporal con el título seleccionado. Vuelve a su capa al activar otra ventana.
- **Ventanas subidas (`DesktopLayer::raise`):** nota nueva, lista abierta desde el widget Próximo evento o una notificación, editor de una invitación. Son un grupo: si el foco pasa a otra ventana nuestra (lParam de `WM_ACTIVATE`), esa también sube y el grupo sigue delante; cuando pasa a otra aplicación, todas vuelven a su capa, en orden de subida y **justo encima de nuestra ventana más alta**, no al fondo.
  - **Trampa:** antes, la lista bajaba al fondo al abrir el editor desde ella, y la nota que tapaba quedaba por encima de la lista.

### Cristal (`Glass`)

- **Desenfoque:** `ACCENT_ENABLE_BLURBEHIND` mediante `SetWindowCompositionAttribute` (API no documentada). Se probaron otras opciones:
  - el acrílico de `DWMWA_SYSTEMBACKDROP_TYPE` se vuelve liso cuando la ventana no está activa;
  - el acrílico accent sale opaco.
- **El desenfoque cubre siempre el rectángulo ENTERO de la ventana e ignora `SetWindowRgn`.** Por eso la ventana de la nota mide exactamente lo mismo que la hoja.
- **La transparencia global se aplica multiplicando el alfa al dibujar.** `WS_EX_LAYERED` anula el desenfoque.
- **Esquinas:** `DWMWCP_ROUNDSMALL` y `DWMWA_BORDER_COLOR = NONE`. `kRadius = 4` coincide con ese redondeo.

### Libretas (`TabsWindow`)

Por la trampa anterior, lo que sobresale de la hoja no puede ir en la ventana de la nota. Cada libreta tiene dos ventanas extra:

1. **Ventana por capas** (`UpdateLayeredWindow`, alfa por píxel, sin cristal), con la hoja de detrás y las pestañas no visibles.
   - Donde no pinta es transparente también para el ratón.
   - Los clics los reenvía a la nota, que es quien gestiona cambiar de hoja y separar.
   - **Color de cristal calculado:** sin desenfoque no tendrían el color de una hoja de cristal. Se pintan con `glassColor(tinte de la hoja, color medio del fondo de pantalla en esa zona)` usando `Wallpaper`, que lee el fondo con WIC al arrancar y cuando cambia. Así una hoja se ve igual delante que detrás.
   - **Radio de esquinas:** la hoja de detrás usa `kBackRadius = 5`. Está medido a 20 aumentos para que su curva se vea igual que la de la nota.
   - **Margen:** la imagen tiene `kOverhangMargin` para que el borde no se corte.
2. **Ventanita de cristal** para la pestaña de la hoja visible, que así tiene exactamente el color de la hoja.
   - Se mete `kTabTuck = 6` DIP bajo la nota para ocultar sus esquinas izquierdas redondeadas.
   - Siempre está **justo debajo de su nota** en el orden Z (`stackBelowNote`, en cada `WM_WINDOWPOSCHANGED` de la nota con cambio de orden).
   - Insertarla "después de" la nota la deja en la misma banda (normal o topmost).
- **Estas ventanas NO son propiedad (owner) de la nota.** Probado: una ventana no puede quedar por encima de las suyas, igual que con el IME, y la nota no subía con Win+D.

### Edición, gestos y vida de las ventanas

- **Editor ligado a una hoja.** Hay un único `TextBuffer` por ventana, ligado a una hoja (`boundCurrent_`/`boundPages_`).
  - Si la hoja cambia por algo externo (agrupar, eliminar, separar), el editor se descarta sin escribir: `editorStale` / `resetEditing`.
  - Esto evitó un fallo grave en el que se sobrescribía otra hoja.
- **Cerrar o eliminar una nota** la oculta al momento y la destruye después desde la ventana de mensajes (`WM_APP+2`), nunca dentro de su propio mensaje.
- **Ventana de mensajes:** es una ventana oculta de primer nivel (no `HWND_MESSAGE`), para recibir `WM_DISPLAYCHANGE`, `TaskbarCreated` y el apagado.
  - `msgWnd_` se asigna en `WM_NCCREATE`: si no, no se creaba y no había guardado diferido.
  - `WM_CLOSE` en ella equivale a Salir guardando.
- **Al apagar o salir** se confirma lo escrito en "Añadir tarea" y se guarda de forma síncrona (`WM_QUERYENDSESSION`).
- **Arrastre:**
  - empieza tras superar `SM_CXDRAG`;
  - el destino al agrupar es la nota visible bajo el ratón (`WindowFromPoint`);
  - el tamaño se conserva en DIPs al cambiar de monitor.

### Calendario

- **Ventanas:** el calendario y sus dos paneles son ventanas de cristal (`GlassWindow`) con la misma capa de escritorio que las notas y ninguna es propiedad de otra. Miden exactamente lo que se ve.
- **Tamaño:** redimensionable desde la esquina, entre `kCalW` × `kCalH` (290 × 266) y `kCalMaxW` × `kCalMaxH` (460 × 446); entre la cabecera y los días hay 12 DIP de aire. `computeCalendarLayout(w, h)` reparte la cuadrícula; al mínimo salen las celdas de 35 × 28 de siempre. Números y letras de la semana crecen con las celdas (`textScale`, hasta 1,5). El tamaño se guarda en DIPs con la posición, y el panel del día crece hasta la altura del calendario + 200.
- **Mismo aspecto que una hoja:** el fondo se pinta con `Renderer::drawSheet`, el mismo que usan las notas, así que color, tinte y transparencia de Ajustes se aplican igual. Al extraerlo se comprobó que las notas quedaban idénticas píxel a píxel.
- **Cadena de paneles** (`chainPanels`): calendario → panel del día → panel de evento a la derecha; si no cabe en el área de trabajo, a la izquierda en orden inverso. Cada panel sube lo necesario para no salirse por abajo. Se recoloca al arrastrar el calendario, al abrir y cerrar el editor y al cambiar el número de eventos.
- **Clic fuera de los paneles:** cierra el de arriba sin guardar (editor y luego lista del día), igual que Esc. Se detecta con un gancho de ratón de bajo nivel (`WH_MOUSE_LL`) que **solo existe mientras hay algún panel abierto**; el gancho solo mira los clics y deja un mensaje al calendario. No cuentan como "fuera" el calendario, sus paneles ni los menús (`#32768`, p. ej. Cortar / Copiar / Pegar).
- **Nada se destruye dentro de su propio mensaje:** la X del calendario publica `WM_COMMAND 7` a la ventana de mensajes, y los paneles piden cerrarse con `WM_APP+20` al calendario (`requestClose`).
- **Doble clic:** abre el día que dejó seleccionado el primer clic. Si ese clic cambió de mes, la celda bajo el segundo clic ya es otro día.
- **Eventos de varios días:** `Event::endDate` es el último día, incluido; vacío en los de un día. Solo se guarda `"endDate"` en los de varios días y, al leer, uno que no sea posterior a `date` se ignora (y los de varios días pierden la hora). Las consultas usan `covers` (`eventsOn`, `hasEvents`, `dayEventsSummary`); las barras del calendario salen de `activeMultiDayEvents` y las marcas de un día de `hasActiveSingleDayEvents`. Los avisos y el latido cuentan solo el primer día; el widget usa `eventWhen` y sigue mostrando el evento hasta `lastDay`. El `DTEND` de un `.ics` de días completos es exclusivo: se resta un día.
  - **Selección de franja** en `CalendarWindow`: `rangeA_`/`rangeB_` (en cualquier orden; `rangeFirst`/`rangeLast` los ordenan) y `hasRange_`. Arrastrar captura el ratón (`cellPressed_`, solo si el día es del mes a la vista); Mayús+clic usa `MK_SHIFT` del propio mensaje, no `GetKeyState`. Un clic normal, la × (`CalHit::ClearRange`) o Esc quitan la franja; Esc la quita antes de cerrar nada. «+ Evento» (`CalHit::AllEvents` con franja) abre el panel del primer día y un `EventPanel` en modo varios días (`from_`/`to_`, «dd/mm/aaaa», `parseDmy`). Nada de esto añade temporizadores.
- **Avisos** (`computeDigest`, `digestText`): de hoy, todos los eventos; próximos, los que estén a 1–3 días si algún recordatorio llega, sin contar el propio día. Se envían como `NIF_INFO` desde el icono de la bandeja; si el icono aún no existe, se envían cuando se añade.
  - Windows 11 solo enseña unas **4 líneas**: el título lleva la cuenta ("Recordatorios: 2 hoy, 1 próximo") y cada evento va en una línea ("Hoy 10:30 · Título", "03/11/2026 · Título (en 2 días)"). Si no cabe todo, la última línea dice "y N más".
  - Cuándo: en cada inicio con el calendario visible; al cambiar de día con un temporizador de un solo disparo (`msToNextMidnight`, +5 s) que se reprograma; y con `WM_POWERBROADCAST`/`PBT_APMRESUMEAUTOMATIC` y `WM_TIMECHANGE`. `lastNotified_` evita repetir el mismo día. Mostrar el calendario desde el menú no avisa.
- **Memoria en reposo: el dibujo se suelta.** Direct2D y DirectWrite (fábricas, render target y cachés) ocupan ~3,5 MB, y los textos maquetados de cada nota ~0,1 MB. Por eso:
  - `Renderer::get()` crea el dibujo al pintar y `Renderer::release()` lo suelta. App lo programa con un temporizador de un solo disparo (`scheduleTrim`, 2 s) cada vez que se crea, tras guardar y al recibir `WM_ACTIVATEAPP` (la ventana de mensajes oculta también lo recibe). Al vencer, solo suelta si ninguna ventana de DeskBoard está delante (`trimNow`); mientras se usa, espera al siguiente `WM_ACTIVATEAPP`. Recrearlo cuesta ~2 ms (20 ms la primera vez, al cargar las DLL).
  - Nadie guarda punteros a recursos de Direct2D del `Renderer` fuera de una llamada. Los `IDWriteTextLayout` que guardan los paneles siguen valiendo: la fábrica compartida de DirectWrite es única en el proceso. Ajustes suelta su render target al cerrarse.
  - `NoteWindow::content()` rehace los textos maquetados si se soltaron; `releaseContent()` los suelta tras pintar o al salir el ratón, si la nota no tiene el foco ni hay un gesto en marcha.
  - Después, `releaseFreeMemory()` (`HeapOptimizeResources`) devuelve al sistema el montón libre.
- **Trampa de memoria: figuras suavizadas en muchas posiciones.** Con el Direct2D por software, pintar ~18 círculos pequeños (o rectángulos redondeados) en posiciones distintas dejaba ~1 MB retenido en el proceso. Por eso los puntos de los días con eventos son cuadrados de 3×3 DIP (`FillRectangle`), que no cuestan nada. Rehacer el render target o la fábrica no libera esa memoria. Al cerrar los paneles se pide al montón que devuelva la memoria libre (`HeapOptimizeResources`).

### Reloj

- **Ventana por capas** (`UpdateLayeredWindow`, alfa por píxel): los analógicos son redondos y el desenfoque accent siempre es rectangular. El fondo es el color que tendría el cristal (`glassColor` del color del reloj sobre `averageUnder` del fondo de pantalla, con el tinte de Ajustes), como las pestañas de las libretas; las esquinas transparentes dejan pasar el ratón.
- **Temporizador:** uno de un solo disparo (`msToNextTick`, +15 ms) al empezar el siguiente minuto, o segundo con «Mostrar segundos»; se reprograma al pintar. Solo existe mientras el reloj está visible. También se repinta al cambiar la hora del sistema, al volver de la suspensión, al cambiar el fondo y el tinte.
- **Memoria:** cada tic pinta con `Renderer`, que se suelta 2 s después. Sin segundos se queda en reposo (~3,6 MB); con segundos nunca pasan 2 s sin pintar y el dibujo sigue cargado (~7,5 MB).
- **Ajustes:** `settings.clock` en `notas.json` (estilo 0..5, `h24`, `seconds`, `date`, color de la paleta o gris, transparencia 0..70, posición y ancho en DIPs). El alto sale del estilo.

### Widgets

- **Base común (`WidgetWindow`):** ventana por capas (alfa por píxel: formas redondas o solo texto con un fondo casi invisible, alfa 1/255, para poder agarrarla), en la capa del escritorio, con «Alinear al arrastrar» y redimensionado desde la esquina (o el borde si es redonda). El ancho se guarda en DIPs y el alto sale del estilo. Cada widget programa su tic de un solo disparo (`SetCoalescableTimer`, para que Windows junte los de varios widgets).
- **Ritmos:** reloj, al siguiente minuto o segundo; fecha, al siguiente minuto (o a medianoche sin hora); monitor, cada 1, 2 o 5 s; próximo evento, al empezar el siguiente evento de hoy o a medianoche, y al cambiar los eventos (`markEventsDirty`).
- **Latido del próximo evento:** es la única animación. Solo existe mientras el widget enseña algún evento de hoy sin pulsar (`seen_`, en memoria: al reiniciar o al volver a mostrar el widget vuelve a latir). Usa un segundo temporizador (`kPulseTimer`, vía `WidgetWindow::onTimer`): un destello de 1,4 s a ~15 fotogramas/s cada 3 s (`pulseLevel`, `msToNextPulseFrame`), quieto el resto. Si lo tapan otras ventanas no pinta y espera al siguiente destello. Medido: 0,52 % de un núcleo latiendo, 0 tapado o ya visto.
- **Monitor tapado:** antes de medir mira con `WindowFromPoint` cinco puntos (centro y esquinas); si ninguno es suyo, no mide ni pinta y solo reprograma. Medido: 4 millones de ciclos en 10 s tapado frente a 233 a la vista (cada 1 s).
- **Lecturas sin PDH:** `GetSystemTimes`, `GlobalMemoryStatusEx`, `IOCTL_DISK_PERFORMANCE` sobre `\\.\C:` (sin permisos de lectura), `GetIfTable2` (interfaces físicas activas) y `GetDiskFreeSpaceExW` por cada letra de `settings.monitor.drives` (texto "CD…", normalizado con `normalizeDrives`; la actividad sigue siendo solo de C:). Las llamadas van entre `SetThreadErrorMode(SEM_FAILCRITICALERRORS)` para que una unidad sin disco no saque el diálogo de Windows; una que falla sale como «no disponible». Leer el espacio puede despertar un disco externo dormido. El alto del monitor crece con el número de unidades (`monitorHeight`). El volumen, con `IAudioEndpointVolume` y su aviso de cambios; no sigue un cambio de dispositivo de audio predeterminado hasta volver a crear el monitor.
- **Procesos del monitor:** una llamada a `NtQuerySystemInformation(SystemProcessInformation)` (vía `GetProcAddress`, estructura propia con `WorkingSetPrivateSize`, la columna «Memoria» del Administrador de tareas). Los nombres son `wstring_view` dentro del búfer, que se pide y se suelta en cada medida. La CPU de cada proceso es su tiempo (núcleo + usuario) desde la medida anterior entre el tiempo total del equipo (`GetSystemTimes`, todos los núcleos); se empareja por pid y hora de creación (pid reutilizado = nuevo). Los de igual nombre se suman (`topProcesses`, probado). Se miden **cada 5 s aunque el monitor vaya a 1 o 2 s**: medirlos cuesta tanto como todo lo demás junto (~3 millones de ciclos por medida). Con la opción apagada no se mide nada y se suelta la medida anterior.
  - **Popup:** `WidgetWindow` arma `TrackMouseEvent(TME_HOVER | TME_LEAVE)` en cada movimiento sin botón (solo si el widget lo pide con `wantsHover`); `WM_MOUSEHOVER` muestra el `TipWindow` de la fila (`monitorProcessAt`, que comparte la geometría del dibujo con `procPlace`). Se oculta al cambiar de fila, al salir, al pulsar, con el menú o al apagar la opción. Ruta y descripción (`SystemStats::processDetails`: `QueryFullProcessImageNameW` y la versión del archivo con `version.dll` cargada y soltada en la llamada) se piden solo al cambiar de proceso; si el nombre del archivo no coincide (pid reutilizado) o el proceso está protegido, no salen. Con el popup abierto, cada medida de procesos lo rehace con la fila de ese momento.
- **Colores:** todo usa `kWidgetColors` (16) y `isWidgetColor` al leer; `kPalette` (6) solo da el color alterno de las notas nuevas. La paleta de las notas va en filas (`swatchGrid`); la del calendario es una capa bajo la cabecera, sin tapar `‹` `›`. Próximo evento guarda `settings.nextEvent.color` (si falta, toma el del calendario), abre su paleta desde el punto de la cabecera y usa `alphaFor` de los ajustes de las notas.
- **Memoria:** el dibujo se suelta 2 s después de pintar. Con un tic de 1 o 2 s (reloj con segundos, monitor) nunca se suelta (~8 MB); con 5 s o más, sí (~4 MB con los cuatro widgets).
- **Fuentes:** `kFontChoices` (las de Windows, Anurati con `page` = web del autor porque su licencia no deja descargarla sola, y un catálogo de Google Fonts con su `url`, comprobadas el 05-12-2026) y `Settings::customFonts` (familias añadidas desde un archivo). Se guarda el nombre; si la fuente desaparece, DirectWrite usa Segoe UI. Cada línea de texto de la fecha y del monitor se reduce si no cabe a lo ancho. Tras una descarga (o una vista previa) el proceso se queda con unos 2-3 MB más: WinHTTP y TLS siguen cargados hasta salir. Reinstalar una fuente ya instalada no falla (el archivo en uso se da por bueno).
  - **Descarga:** `winhttp.dll` se enlaza con carga diferida (`/DELAYLOAD`): solo se carga al descargar. El hilo deja el archivo en `%TEMP%` y avisa a la ventana de mensajes (`kFontDownloadedMsg`); la instalación y el aviso a DirectWrite van en el hilo de la interfaz. Tras instalar, `FontInstaller::refresh` pide a DirectWrite que vuelva a mirar y suelta el `Renderer` para rehacer los formatos de texto.
  - **La familia** de un archivo se lee con un conjunto de fuentes de DirectWrite (`IDWriteFontSetBuilder1`, propiedad de familia WWS), la misma que busca `FindFamilyName`.
- **Volumen:** además del aviso de volumen, `IMMNotificationClient` avisa de altavoces conectados, quitados o elegidos como predeterminados: `rebind()` vuelve a buscar el predeterminado. Sin ninguno, «Sin audio». La barra se arrastra con un arrastre propio del widget (`beginDragAt`), que no lo mueve.
- **Transparencia al 100 %:** el fondo nunca baja de alfa 0,01, para poder agarrar el widget y para que el monitor sepa si está tapado (`WindowFromPoint` ignora los píxeles con alfa 0).

### Eventos cancelados

- `Event.cancelled` (`"cancelled": true` en `eventos.json`). No cuentan para los avisos (`computeDigest`) ni para la marca del día (`hasActiveEvents`); la línea inferior usa `dayEventsSummary`.
- Importar una cancelación de una reunión que ya existe la marca cancelada (`ImportAction::MarkCancelled`); una invitación nueva la reactiva.
- Clic en una notificación (`NIN_BALLOONUSERCLICK`): `App::showAgendaFromNotice` abre la lista de todos los eventos delante (`DesktopLayer::raise`). No hay botones en la notificación: harían falta las notificaciones modernas de Windows (registro en Inicio y más memoria).

### Importar invitaciones

- **Entradas:**
  - **línea de órdenes:** el primer argumento que no empieza por `--` es el archivo;
  - **doble clic con DeskBoard ya abierto:** la segunda instancia encuentra el mutex, manda la ruta en un `WM_COPYDATA` (`dwData` = `0x44424943`, "DBIC", UTF-16) a `DeskBoardMessageWindow` y sale. Antes llama a `AllowSetForegroundWindow` para que la primera pueda activar el editor;
  - **soltar archivos** (`DragAcceptFiles` / `WM_DROPFILES`) en el calendario: el primer `.ics` o `.eml`.
- **Cola:** `App::importFile` solo pone la ruta en cola y publica un mensaje: nunca se importa dentro de `WM_COPYDATA` o `WM_DROPFILES`. Se atiende una cada vez; mientras el panel de una importación sigue abierto (`CalendarWindow::importOpen`), las demás esperan, y al cerrarlo el calendario avisa (`importPanelClosed`). Al abrir varios `.ics` a la vez, cada copia de Windows espera hasta 5 s a que exista la ventana de mensajes de la primera.
- **Flujo** (`App::importNow`): `readSmallFile` (5 MB como mucho) → `readInvitation` (un `.ics` se intenta primero como iCalendar y, si no, como correo; un `.eml`, como correo) → `parseIcs` → `toImported` (hora local con `SystemTimeToTzSpecificLocalTime`) → `planImport`. Si el calendario está oculto, se muestra. `CalendarWindow::importPlan` abre el panel del día del borrador y el editor relleno al lado, o el día con `confirmId` (cancelación). El resto son avisos `NIF_INFO`.
- **El mismo evento se reconoce por su `UID`**, que se guarda en `eventos.json` (`"uid"`, solo si lo tiene). La actualización usa `updateEvent(…, keepDate = false)` para moverlo de día. Los recordatorios del evento ya importado se conservan si la invitación no trae ninguno.
- **Delante de todo:** se importa desde el Explorador o el correo, que tapan el escritorio. Por eso el panel que pide una respuesta se sube con `DesktopLayer::raise`, como una nota nueva, y vuelve a su capa al perder la activación.
  - **Trampa:** `EVENT_SYSTEM_FOREGROUND` llega con retraso. Al recrear el panel del día, que era la ventana activa, Windows activa un momento otra aplicación, y ese aviso llegaba después de `raise` y bajaba el editor. `onForeground` solo baja la ventana si el primer plano actual (`GetForegroundWindow`) no es nuestro.
- **Registro "Abrir con":** `HKCU\Software\Classes\DeskBoard.ics` (`shell\open\command` = `"exe" "%1"`, icono del exe) y el valor `DeskBoard.ics` en `.ics\OpenWithProgids`. No toca `UserChoice`: Windows pregunta la primera vez. Al arrancar (fuera del modo de prueba), si está registrado con otra ruta, se corrige, igual que "Iniciar con Windows".
- **Zonas horarias:** primero la `VTIMEZONE` del archivo; si no la trae, el nombre de Windows en el registro (`Time Zones\<nombre>\TZI`) o, si es IANA ("Europe/Madrid"), `ucal_getWindowsTimeZoneID` de `icu.dll`, que se carga y se descarga en el momento. Sin zona conocida se toma como hora local.
- **Series:** la regla (`RRULE`) se aplica en la zona del organizador, o en UTC, y la fecha elegida se pasa después a hora local: así el día de la semana y el horario de verano son los suyos. Se busca desde ayer y se salta la que ya haya pasado en hora local, y también las sesiones anuladas (`EXDATE`, pasadas a la zona del inicio si vienen en UTC).
- **Archivos hostiles:** 5 MB, 16 componentes anidados y 1000 eventos por archivo como mucho. DAILY y WEEKLY saltan directamente hasta hoy (contando las fechas saltadas para `COUNT`), y todas las series de una importación comparten un presupuesto de 200 000 fechas. Las reglas de zona con `UNTIL` dejan de valer tras esa fecha.
- **Descripción en 3 líneas** en el panel del día. **Trampa:** `IDWriteTextLayout::GetLineMetrics` con un búfer pequeño devuelve `E_NOT_SUFFICIENT_BUFFER` **sin rellenarlo**. Hay que pedir antes el número de líneas (`GetLineMetrics(nullptr, 0, &n)`); con el búfer sin rellenar, la app se quedaba colgada en un bucle.

## Pruebas y verificación

- **Pruebas unitarias:** `build.cmd test`. Cubren modelo, JSON, guardado, editor, monitores, layout, autostart, fondo de pantalla, fechas, eventos y avisos, el layout del calendario y sus paneles, y la importación de invitaciones (iCalendar, zonas horarias, series, correos .eml, registro "Abrir con" con nombres de prueba).
- **La interfaz se verificó con entrada simulada** (`SendInput`), con la opción `--data=<carpeta>` para no tocar los datos reales:
  - capturas con Win+D y comparación ampliada;
  - comprobación del orden Z con `EnumWindows`;
  - comprobación de `notas.json`.

  Los scripts no están en el repositorio. Se reconstruyen fácilmente con PowerShell, `keybd_event`/`mouse_event`, `SetCursorPos` y `Graphics.CopyFromScreen`.
  - El script debe ser **consciente del DPI por monitor** (`SetProcessDpiAwarenessContext(-4)`). Si no, Windows traduce las coordenadas de los monitores con otra escala y los tamaños medidos engañan.
  - `PrintWindow(h, hdc, 2)` captura lo que pinta una ventana aunque esté al fondo, detrás de otras: sirve para comparar píxel a píxel sin Win+D.
  - En PowerShell, `$null` en un parámetro `string` llega como `""`: para `FindWindow` hay que pasar `[NullString]::Value`.
- **Modo de prueba (`--data=`):** sin instancia única y sin tocar el valor de "Iniciar con Windows" ni la asociación de `.ics` (ni corregir su ruta ni cambiarlos desde el menú), para que una copia de prueba nunca se quede con el inicio de la instalación real.
- **Trampa de las apps empaquetadas (MSIX):** un proceso lanzado desde una aplicación empaquetada (por ejemplo, un terminal o editor instalado desde la Store) ve `%APPDATA%` y `HKCU` virtualizados: lo que escribe va a `%LOCALAPPDATA%\Packages\<paquete>\LocalCache\Roaming\`, y esa copia **tapa** los archivos reales. El disco real se ve por `\\localhost\c$\Users\...` y el registro real con `Get-CimInstance Win32_StartupCommand`. Conviene probar siempre con `--data=` en una carpeta propia y abrir el programa instalado desde el Explorador.

## Medidas de referencia

06-12-2026, Ryzen 9 9950X3D, Windows 11. Cada situación: 10 s de reposo tras arrancar y 45 s de medida. CPU con
`TotalProcessorTime` (resolución de 15,6 ms) contrastada con `QueryProcessCycleTime`; memoria privada con
`Win32_PerfFormattedData_PerfProc_Process.WorkingSetPrivate`.

| Situación | CPU (% de un núcleo) | Memoria privada |
|---|---|---|
| Solo el icono | 0 | 1,5 MB |
| 1 nota / 12 notas | 0 | 2,1 / 2,3 MB |
| 1 nota + calendario + próximo evento | 0 | 2,2 MB |
| + reloj sin segundos / con segundos | 0,03 / 0,10 | 2,3 / 4,1 MB |
| + fecha con hora | 0 | 2,3 MB |
| + monitor cada 5 s / 2 s / 1 s | 0,20 / 0,34 / 0,75 | 4,4 / 5,0 / 5,1 MB |
| + monitor cada 1 s tapado | 0,03 | 2,6 MB |
| Todo (reloj con segundos, fecha, monitor cada 1 s) | 0,79 | 6,3 MB |
| Panel «Configuración» abierto | 0 | 5,5 MB |

- **Arranque en caliente:** el calendario aparece a los ~100 ms.
- **Ejecutable:** unos 790 KB.
