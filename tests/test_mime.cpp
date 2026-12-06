#include <string>

#include "model/Mime.h"
#include "testlib.h"

namespace {

// Teams / Outlook: multipart/mixed -> multipart/alternative (texto, HTML, text/calendar en base64) -> PDF adjunto.
const char* const kEmlTeams =
    "From: Laura Martin Ruiz <laura.martin@example.com>\r\n"
    "Subject: =?utf-8?Q?Fase_3?=\r\n"
    "MIME-Version: 1.0\r\n"
    "Content-Type: multipart/mixed;\r\n\tboundary=\"_004_mixto_\"\r\n"
    "\r\n"
    "--_004_mixto_\r\n"
    "Content-Type: multipart/alternative; boundary=\"_000_alt_\"\r\n"
    "\r\n"
    "--_000_alt_\r\n"
    "Content-Type: text/plain; charset=\"utf-8\"\r\n"
    "Content-Transfer-Encoding: quoted-printable\r\n"
    "\r\n"
    "Hola Ana:\r\n"
    "--_000_alt_\r\n"
    "Content-Type: text/html; charset=\"utf-8\"\r\n"
    "\r\n"
    "<p>Hola</p>\r\n"
    "--_000_alt_\r\n"
    "Content-Type: text/calendar; charset=\"utf-8\"; method=REQUEST\r\n"
    "Content-Transfer-Encoding: base64\r\n"
    "\r\n"
    "QkVHSU46VkNBTEVOREFSDQpNRVRIT0Q6UkVRVUVTVA0KQkVHSU46VkVWRU5UDQpTVU1NQVJZOlJl\r\n"
    "dW5pw7NuDQpEVFNUQVJUOjIwMjYxMTAzVDA4MzAwMFoNCkVORDpWRVZFTlQNCkVORDpWQ0FMRU5E\r\n"
    "QVINCg==\r\n"
    "\r\n"
    "--_000_alt_--\r\n"
    "\r\n"
    "--_004_mixto_\r\n"
    "Content-Type: application/pdf; name=\"doc.pdf\"\r\n"
    "Content-Disposition: attachment; filename=\"doc.pdf\"\r\n"
    "Content-Transfer-Encoding: base64\r\n"
    "\r\n"
    "JVBERi0xLjQK\r\n"
    "--_004_mixto_--\r\n";

// Quoted-printable en windows-1252 ("Reunión" = Reuni=F3n) y líneas partidas con "=" final.
const char* const kEmlQp =
    "Content-Type: multipart/alternative; boundary=b1\r\n"
    "\r\n"
    "--b1\r\n"
    "Content-Type: text/plain\r\n"
    "\r\n"
    "texto\r\n"
    "--b1\r\n"
    "Content-Type: text/calendar; method=REQUEST; charset=windows-1252\r\n"
    "Content-Transfer-Encoding: quoted-printable\r\n"
    "\r\n"
    "BEGIN:VCALENDAR\r\n"
    "BEGIN:VEVENT\r\n"
    "SUMMARY:Reuni=F3n de proyecto muy larga que el correo par=\r\n"
    "te en dos l=EDneas\r\n"
    "DTSTART:20261103T083000Z\r\n"
    "END:VEVENT\r\n"
    "END:VCALENDAR\r\n"
    "--b1--\r\n";

// Invitación como adjunto normal (sin parte text/calendar), con LF en lugar de CRLF.
const char* const kEmlAdjunto =
    "Content-Type: multipart/mixed; boundary=\"zz\"\n"
    "\n"
    "--zz\n"
    "Content-Type: text/plain\n"
    "\n"
    "Te mando la convocatoria.\n"
    "--zz\n"
    "Content-Type: application/octet-stream; name=\"invite.ics\"\n"
    "Content-Disposition: attachment; filename=\"invite.ics\"\n"
    "\n"
    "BEGIN:VCALENDAR\n"
    "BEGIN:VEVENT\n"
    "SUMMARY:Adjunto\n"
    "END:VEVENT\n"
    "END:VCALENDAR\n"
    "--zz--\n";

const char* const kEmlSinInvitacion =
    "Content-Type: multipart/alternative; boundary=b2\r\n\r\n--b2\r\nContent-Type: text/plain\r\n\r\nHola\r\n--b2--\r\n";

}  // namespace

TEST(mime_teams_base64_anidado) {
  const auto ics = extractCalendarFromEmail(kEmlTeams);
  CHECK(ics.has_value());
  if (!ics) return;
  CHECK(ics->find("BEGIN:VCALENDAR") == 0);
  CHECK(ics->find("SUMMARY:Reuni\xC3\xB3n\r\n") != std::string::npos);
  CHECK(ics->find("END:VCALENDAR") != std::string::npos);
}

TEST(mime_quoted_printable_windows_1252) {
  const auto ics = extractCalendarFromEmail(kEmlQp);
  CHECK(ics.has_value());
  if (!ics) return;
  CHECK(ics->find("SUMMARY:Reuni\xC3\xB3n de proyecto muy larga que el correo parte en dos l\xC3\xADneas") !=
        std::string::npos);
}

TEST(mime_adjunto_ics) {
  const auto ics = extractCalendarFromEmail(kEmlAdjunto);
  CHECK(ics && ics->find("SUMMARY:Adjunto") != std::string::npos);
}

TEST(mime_sin_invitacion) {
  CHECK(!extractCalendarFromEmail(kEmlSinInvitacion));
  CHECK(!extractCalendarFromEmail("basura sin cabeceras"));
  CHECK(!extractCalendarFromEmail(""));
  // Una sola parte text/calendar sin multipart también vale.
  const auto solo = extractCalendarFromEmail("Content-Type: text/calendar\r\n\r\nBEGIN:VCALENDAR\r\nEND:VCALENDAR\r\n");
  CHECK(solo && solo->find("BEGIN:VCALENDAR") == 0);
}
