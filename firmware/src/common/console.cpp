#include "bringup.h"
#include "params.h"

static int nOk, nBad;

void resultTag(bool ok, const char *name)
{
  ok ? nOk++ : nBad++;
  Dbg.print(ok ? "[OK] " : "[LOI] ");
  Dbg.print(name);
  Dbg.print(": ");
}

static void execute(char *line)
{
  char *arg = strchr(line, ' ');
  if (arg) *arg++ = 0;
  else arg = line + strlen(line);

  nOk = nBad = 0;
  bool found = paramsCommand(line, arg);
  for (int i = 0; i < CMD_COUNT; i++) {
    const Cmd &c = CMDS[i];
    if (!strcmp(line, c.name) || (!strcmp(line, "all") && c.inAll)) {
      found = true;
      c.run(arg);
    }
  }
  if (!found) {
    Dbg.println("all - chay het cac phep thu tu dong");
    Dbg.println("set, save, default - xem, doi, luu thong so");
    for (int i = 0; i < CMD_COUNT; i++) {
      Dbg.print(CMDS[i].name);
      Dbg.print(" - ");
      Dbg.println(CMDS[i].help);
    }
  }
  // flash.py chờ dòng này để biết lệnh đã xong
  Dbg.print("KET QUA: ");
  Dbg.print(nOk);
  Dbg.print(" OK, ");
  Dbg.print(nBad);
  Dbg.println(" LOI");
}

void consolePoll()
{
  static char buf[40];
  static unsigned len = 0;
  while (Dbg.available()) {
    char c = Dbg.read();
    if (c == '\r' || c == '\n') {
      buf[len] = 0;
      if (len) execute(buf);
      len = 0;
    } else if (len < sizeof(buf) - 1) {
      buf[len++] = c;
    }
  }
}

void flushInput()
{
  delay(5);
  while (Dbg.available()) Dbg.read();
}

bool askNumber(float &v, bool (*idle)())
{
  char s[12];
  unsigned len = 0;
  for (const uint32_t t0 = millis(); millis() - t0 < 120000 && idle();) {
    if (!Dbg.available()) continue;
    const char c = Dbg.read();
    if (c != '\r' && c != '\n') {
      if (len < sizeof s - 1) s[len++] = c;
      continue;
    }
    if (!len) continue;
    s[len] = 0;
    v = parseNum(s);
    return s[0] != 'x';
  }
  return false;
}
