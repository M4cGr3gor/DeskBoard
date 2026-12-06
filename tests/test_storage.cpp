#include <windows.h>

#include <fstream>
#include <string>

#include "model/Serialize.h"
#include "platform/Storage.h"
#include "testlib.h"

static bool operator==(const TodoItem& a, const TodoItem& b) { return a.text == b.text && a.done == b.done; }
static bool operator==(const Page& a, const Page& b) {
  return a.title == b.title && a.color == b.color && a.type == b.type && a.text == b.text && a.items == b.items;
}
static bool operator==(const Placement& a, const Placement& b) {
  return a.monitorId == b.monitorId && a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}
static bool operator==(const Book& a, const Book& b) {
  return a.id == b.id && a.pages == b.pages && a.current == b.current && a.place == b.place && a.open == b.open;
}

namespace {
bool same(const AppState& a, const AppState& b) {
  return a.books == b.books && a.nextId == b.nextId && a.settings.tintPercent == b.settings.tintPercent &&
         a.settings.transparencyPercent == b.settings.transparencyPercent &&
         a.settings.autostart == b.settings.autostart;
}

AppState sample(int variant) {
  AppState s;
  s.settings = {60, 20, true};
  Book a;
  a.id = 1;
  a.place = {L"\\\\?\\DISPLAY#GSM5B09#5&1a2b#0&UID4353#{e6f07b5f}", -1900, 40, 220, 190};
  Page p;
  p.title = L"Comillas \" barra \\ tab\t ñ á ü 😀";
  p.text = L"línea 1\nlínea 2\r\n\u0001fin";
  a.pages.push_back(p);
  Page t;
  t.title = L"Compra";
  t.color = 0x5DCAA5;
  t.type = PageType::Todo;
  t.items = {{L"Leche", true}, {L"Pan", false}};
  a.pages.push_back(t);
  a.current = 1;
  s.books.push_back(a);
  Book b;
  b.id = 7;
  b.open = false;
  b.pages.push_back(Page{});
  b.pages[0].title = variant == 1 ? L"Uno" : L"Dos";
  s.books.push_back(b);
  s.nextId = 8;
  return s;
}

std::wstring freshDir(const wchar_t* name) {
  const std::wstring d = testlib::tempDir(std::wstring(L"notas_") + name);
  for (auto f : {L"\\notas.json", L"\\notas.json.bak", L"\\notas.json.tmp", L"\\notas.json.corrupt"})
    DeleteFileW((d + f).c_str());
  return d;
}

void writeRaw(const std::wstring& path, const char* data) {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  f << data;
}

bool exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

}  // namespace

TEST(ida_y_vuelta_conserva_todo) {
  AppState s = sample(1);
  auto r = deserialize(serialize(s));
  CHECK(r.has_value());
  CHECK(r && same(*r, s));
}

TEST(json_invalido_devuelve_nullopt) {
  CHECK(!deserialize("{"));
  CHECK(!deserialize(""));
  CHECK(!deserialize("{\"books\":[]}"));
  CHECK(!deserialize("{\"version\":1,\"books\":[{\"id\":"));
}

TEST(guardar_y_cargar) {
  auto dir = freshDir(L"a");
  AppState s = sample(1);
  CHECK(saveState(dir, s));
  CHECK(same(loadState(dir), s));
}

TEST(guardar_dos_veces_deja_respaldo) {
  auto dir = freshDir(L"b");
  CHECK(saveState(dir, sample(1)));
  CHECK(saveState(dir, sample(2)));
  CHECK(same(loadState(dir), sample(2)));
  std::wstring bak = dir + L"\\notas.json.bak";
  CHECK(exists(bak));
  std::ifstream f(bak, std::ios::binary);
  std::string data((std::istreambuf_iterator<char>(f)), {});
  auto r = deserialize(data);
  CHECK(r && same(*r, sample(1)));
}

TEST(archivo_corrupto_usa_respaldo_y_lo_aparta) {
  auto dir = freshDir(L"c");
  CHECK(saveState(dir, sample(1)));
  CHECK(saveState(dir, sample(2)));
  writeRaw(dir + L"\\notas.json", "{\"vers");
  CHECK(same(loadState(dir), sample(1)));
  CHECK(exists(dir + L"\\notas.json.corrupt"));
}

TEST(tmp_a_medias_se_ignora) {
  auto dir = freshDir(L"d");
  CHECK(saveState(dir, sample(1)));
  writeRaw(dir + L"\\notas.json.tmp", "basura");
  CHECK(same(loadState(dir), sample(1)));
}

TEST(archivo_bloqueado_un_momento_no_se_trata_como_corrupto) {
  auto dir = freshDir(L"f");
  CHECK(saveState(dir, sample(1)));
  CHECK(saveState(dir, sample(2)));
  // Otro programa (copias, sincronización) tiene notas.json abierto en exclusiva durante 300 ms.
  HANDLE lock = CreateFileW((dir + L"\\notas.json").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
  CHECK(lock != INVALID_HANDLE_VALUE);
  HANDLE t = CreateThread(nullptr, 0, [](LPVOID h) -> DWORD { Sleep(300); CloseHandle(h); return 0; }, lock, 0, nullptr);
  CHECK(same(loadState(dir), sample(2)));
  CHECK(!exists(dir + L"\\notas.json.corrupt"));
  WaitForSingleObject(t, INFINITE);
  CloseHandle(t);
}

TEST(archivo_vacio_usa_respaldo) {
  auto dir = freshDir(L"g");
  CHECK(saveState(dir, sample(1)));
  CHECK(saveState(dir, sample(2)));
  writeRaw(dir + L"\\notas.json", "");
  CHECK(same(loadState(dir), sample(1)));
}

TEST(ambos_corruptos_estado_vacio_sin_borrar_nada) {
  auto dir = freshDir(L"h");
  writeRaw(dir + L"\\notas.json", "{\"vers");
  writeRaw(dir + L"\\notas.json.bak", "basura");
  CHECK(loadState(dir).books.empty());
  CHECK(exists(dir + L"\\notas.json.corrupt"));
  CHECK(exists(dir + L"\\notas.json.bak"));
}

TEST(guardado_fallido_queda_registrado) {
  auto dir = freshDir(L"i");
  DeleteFileW((dir + L"\\errores.log").c_str());
  RemoveDirectoryW((dir + L"\\notas.json").c_str());
  CreateDirectoryW((dir + L"\\notas.json").c_str(), nullptr);  // no se puede reemplazar: es una carpeta
  CHECK(!saveState(dir, sample(1)));
  CHECK(exists(dir + L"\\errores.log"));
  RemoveDirectoryW((dir + L"\\notas.json").c_str());
}

TEST(valores_cargados_se_corrigen) {
  auto r = deserialize(
      "{\"version\":1,\"settings\":{\"tint\":500,\"transparency\":-3},\"nextId\":2,\"books\":["
      "{\"id\":1,\"place\":{\"monitor\":\"A\",\"x\":10.0,\"y\":20.6,\"w\":5,\"h\":1},\"pages\":[{\"title\":\"a\"}]},"
      "{\"id\":1,\"place\":{\"w\":200,\"h\":180},\"pages\":[{\"title\":\"b\"}]}]}");
  CHECK(r.has_value());
  if (!r) return;
  CHECK_EQ(r->settings.tintPercent, 80);
  CHECK_EQ(r->settings.transparencyPercent, 0);
  CHECK_EQ(r->books.size(), 2u);
  CHECK_EQ(r->books[0].place.w, 150);  // tamaño mínimo
  CHECK_EQ(r->books[0].place.h, 110);
  CHECK_EQ(r->books[0].place.x, 10);   // decimales aceptados (se redondean)
  CHECK_EQ(r->books[0].place.y, 21);
  CHECK(r->books[0].id != r->books[1].id);  // ids repetidos: se renumera el segundo
  CHECK(r->nextId > r->books[0].id && r->nextId > r->books[1].id);
}

TEST(sin_archivos_estado_vacio) {
  auto dir = freshDir(L"e");
  AppState s = loadState(dir);
  CHECK(s.books.empty());
  CHECK_EQ(s.settings.tintPercent, 45);
}

TEST(ruta_de_datos_por_nombre) {
  // Sin llamar a defaultDataDir(): crearía la carpeta real de %APPDATA%.
  CHECK(appDataPath(L"DeskBoard").ends_with(L"\\DeskBoard"));
  CHECK(appDataPath(L"Otra").ends_with(L"\\Otra"));
}

TEST(archivo_bloqueado_al_arrancar_no_se_sustituye) {
  // Otro programa lo tiene en exclusiva más tiempo que los reintentos: no vale ni el .bak ni un estado vacío, porque
  // el siguiente guardado machacaría el archivo bueno. La carga avisa y no aparta nada.
  auto dir = freshDir(L"j");
  CHECK(saveState(dir, sample(1)));
  CHECK(saveState(dir, sample(2)));
  HANDLE lock = CreateFileW((dir + L"\\notas.json").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
  CHECK(lock != INVALID_HANDLE_VALUE);
  bool unreadable = false;
  loadState(dir, &unreadable);
  CloseHandle(lock);
  CHECK(unreadable);
  CHECK(!exists(dir + L"\\notas.json.corrupt"));
  CHECK(same(loadState(dir), sample(2)));
}

TEST(archivo_que_no_existe_no_es_ilegible) {
  bool unreadable = true;
  loadState(freshDir(L"k"), &unreadable);
  CHECK(!unreadable);
  unreadable = true;
  loadEvents(freshDir(L"l"), &unreadable);
  CHECK(!unreadable);
}
