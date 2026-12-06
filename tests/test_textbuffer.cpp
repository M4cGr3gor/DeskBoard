#include "model/TextBuffer.h"
#include "testlib.h"

TEST(insertar_reemplaza_seleccion) {
  TextBuffer b(L"hola mundo");
  b.setCaret(0, false);
  b.setCaret(4, true);
  b.insert(L"adiós");
  CHECK(b.text() == L"adiós mundo");
  CHECK_EQ(b.caret(), 5u);
}

TEST(una_linea_convierte_saltos) {
  TextBuffer b(L"", false);
  b.insert(L"a\r\nb");
  CHECK(b.text() == L"a b");
}

TEST(no_parte_emoji) {
  TextBuffer b(L"a😀b");
  b.setCaret(3, false);
  b.backspace();
  CHECK(b.text() == L"ab");
  CHECK_EQ(b.caret(), 1u);
  TextBuffer c(L"a😀b");
  c.setCaret(2, false);
  CHECK(c.caret() == 1u || c.caret() == 3u);
}

TEST(mover_por_palabras) {
  TextBuffer b(L"uno dos tres");
  b.setCaret(0, false);
  b.moveRight(false, true);
  CHECK_EQ(b.caret(), 4u);
  b.moveRight(true, true);
  CHECK(b.selectedText() == L"dos ");
}

TEST(inicio_y_fin_de_linea) {
  TextBuffer b(L"ab\ncd");
  b.setCaret(4, false);
  b.lineHome(false);
  CHECK_EQ(b.caret(), 3u);
  b.lineEnd(false);
  CHECK_EQ(b.caret(), 5u);
}

TEST(deshacer_agrupa_tecleo) {
  TextBuffer b;
  for (auto c : std::wstring(L"hola")) b.insert(std::wstring(1, c));
  b.insert(L"\n");
  b.insert(L"x");
  b.undo();
  CHECK(b.text() == L"hola\n");
  b.undo();
  CHECK(b.text() == L"hola");
  b.undo();
  CHECK(b.text() == L"");
  b.redo();
  CHECK(b.text() == L"hola");
}

TEST(acentos_y_ene) {
  TextBuffer b;
  b.insert(L"á");
  b.insert(L"ñ");
  CHECK(b.text() == L"áñ");
}

TEST(historial_de_deshacer_limitado) {
  TextBuffer b;
  for (int i = 0; i < 500; ++i) b.insert(L"\n");
  CHECK(b.undoDepth() <= 100u);
  b.setText(std::wstring(5000, L'x'));
  for (int i = 0; i < 5000; ++i) b.backspace();
  CHECK(b.undoDepth() <= 100u);
}

TEST(retrocesos_seguidos_se_deshacen_juntos) {
  TextBuffer b(L"hola");
  b.backspace();
  b.backspace();
  CHECK(b.text() == L"ho");
  b.undo();
  CHECK(b.text() == L"hola");
}

TEST(suprimir_y_borrar_seleccion) {
  TextBuffer b(L"abc");
  b.setCaret(1, false);
  b.del();
  CHECK(b.text() == L"ac");
  b.selectAll();
  b.backspace();
  CHECK(b.text().empty());
  CHECK(b.changed());
}
