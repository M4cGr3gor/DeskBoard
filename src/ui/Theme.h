#pragma once
// Constantes visuales (DIPs). Referencia: docs/maqueta-cristal.html.

inline constexpr float kTitleSize = 14.f;
inline constexpr float kBodySize = 13.f;
inline constexpr float kSmallSize = 11.f;
inline constexpr float kLeftBorder = 4.f;
inline constexpr float kRadius = 4.f;  // igual que el redondeo pequeño de Windows 11 (DWMWCP_ROUNDSMALL)
inline constexpr float kHeaderH = 30.f;
inline constexpr float kPad = 10.f;
inline constexpr float kTabStripW = 14.f;
inline constexpr float kBackOffset = 6.f;  // la hoja de detrás asoma desplazada a la derecha y abajo
inline constexpr float kTabOut = 12.f;     // lo que sobresalen las pestañas más allá de la hoja de detrás
inline constexpr float kTabTuck = 6.f;     // la pestaña de cristal se mete bajo la nota: oculta sus esquinas izquierdas
inline constexpr float kBackRadius = 5.f;  // la hoja de detrás debe verse con el mismo redondeo que la nota
inline constexpr float kOverhangMargin = 2.f;  // margen de la imagen de pestañas: los bordes no se cortan
inline constexpr float kUnderOffset = 5.f;  // hasta 2 hojas detrás -> 10 DIP
inline constexpr float kTabW = 12.f;
inline constexpr float kTabH = 22.f;
inline constexpr float kTabGap = 5.f;
inline constexpr float kRowGap = 2.f;
inline constexpr float kButton = 20.f;
inline constexpr float kCheckSize = 14.f;
inline constexpr float kSwatch = 18.f;
inline constexpr float kDetachDistance = 25.f;

// Calendario y sus paneles (referencia: docs/maqueta-calendario.html). Tamaño mínimo y máximo en Model.h.
inline constexpr float kCalHeaderH = 30.f;
inline constexpr float kCalHeaderGap = 12.f;  // aire entre la cabecera y la fila L M X J V S D
inline constexpr float kCalWeekdayH = 20.f;
inline constexpr float kCalCellW = 35.f;
inline constexpr float kCalCellH = 28.f;
inline constexpr float kCalStatusH = 24.f;
inline constexpr float kDayPanelW = 250.f;
inline constexpr float kEventPanelW = 260.f;
inline constexpr float kEventPanelH = 330.f;
inline constexpr float kPanelGap = 8.f;

inline constexpr float kBorderAlpha = 0.30f;
inline constexpr float kIconAlpha = 0.80f;
inline constexpr float kDoneAlpha = 0.55f;
inline constexpr float kPlaceholderAlpha = 0.60f;
inline constexpr float kTabAlpha = 0.85f;
inline constexpr float kOverhangAlpha = 0.9f;  // hoja de detrás y pestañas: sin cristal detrás, casi opacas
inline constexpr float kUnderTintFactor = 0.70f;
