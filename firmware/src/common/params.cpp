#include "bringup.h"
#include "params.h"

// Trang 1 KB cuối của Flash 64 KB; platformio.ini giới hạn firmware 63 KB nên không bao giờ đè lên
static const uint32_t PAGE = 0x0800FC00;
static const uint32_t MAGIC = 0x50415231;            // "PAR1"
static const int MAX_PARAMS = 32;
struct Item { uint32_t key; float value; };
struct Store { uint32_t magic, count, crc; Item item[MAX_PARAMS]; };

static float defaults[MAX_PARAMS];

__attribute__((weak)) void beforeSave() {}

static uint32_t hash(const uint8_t *p, int n)        // FNV-1a
{
  uint32_t h = 2166136261u;
  while (n--) h = (h ^ *p++) * 16777619u;
  return h;
}
static uint32_t keyOf(const Param &p) { return hash((const uint8_t *)p.name, strlen(p.name)); }
static bool valid(const Param &p, float v) { return v >= p.min && v <= p.max; }   // NaN cũng bị loại

void paramsBegin()
{
  for (int i = 0; i < PARAM_COUNT; i++) defaults[i] = *PARAMS[i].value;
  const Store &s = *(const Store *)PAGE;
  if (s.magic != MAGIC || s.count > MAX_PARAMS || s.crc != hash((const uint8_t *)s.item, s.count * sizeof(Item))) return;
  for (int i = 0; i < PARAM_COUNT; i++)
    for (uint32_t k = 0; k < s.count; k++)
      if (s.item[k].key == keyOf(PARAMS[i]) && valid(PARAMS[i], s.item[k].value)) *PARAMS[i].value = s.item[k].value;
}

bool paramsSave()
{
  static Store s;
  s.magic = MAGIC;
  s.count = PARAM_COUNT;
  for (int i = 0; i < PARAM_COUNT; i++) s.item[i] = {keyOf(PARAMS[i]), *PARAMS[i].value};
  s.crc = hash((const uint8_t *)s.item, s.count * sizeof(Item));
  const uint32_t bytes = offsetof(Store, item) + s.count * sizeof(Item);

  beforeSave();
  FLASH_EraseInitTypeDef e = {};
  e.TypeErase = FLASH_TYPEERASE_PAGES;
  e.PageAddress = PAGE;
  e.NbPages = 1;
  uint32_t bad;
  HAL_FLASH_Unlock();
  bool ok = HAL_FLASHEx_Erase(&e, &bad) == HAL_OK;
  for (uint32_t i = 0; ok && i < bytes; i += 4)
    ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, PAGE + i, *(const uint32_t *)((const uint8_t *)&s + i)) == HAL_OK;
  HAL_FLASH_Lock();
  return ok && memcmp((const void *)PAGE, &s, bytes) == 0;
}

static void show(int i)
{
  const Param &p = PARAMS[i];
  Dbg.print(*p.value == defaults[i] ? "  " : "* ");  // * = khác mặc định trong code
  Dbg.print(p.name);
  Dbg.print(" = ");
  Dbg.print(*p.value, fabsf(*p.value) < 1 ? 6 : 3);
  Dbg.print("   ");
  Dbg.println(p.help);
}

bool paramsCommand(const char *cmd, const char *arg)
{
  if (!strcmp(cmd, "save")) {
    const bool ok = paramsSave();
    report(ok, "save", ok ? "da luu, giu nguyen khi reset va khi nap lai firmware" : "ghi Flash hong");
  } else if (!strcmp(cmd, "default")) {
    for (int i = 0; i < PARAM_COUNT; i++) *PARAMS[i].value = defaults[i];
    report(true, "default", "da ve mac dinh, go save de luu");
  } else if (!strcmp(cmd, "set")) {
    const char *num = strchr(arg, ' ');
    if (!*arg) {
      for (int i = 0; i < PARAM_COUNT; i++) show(i);
      return true;
    }
    for (int i = 0; num && i < PARAM_COUNT; i++) {
      const Param &p = PARAMS[i];
      if (strlen(p.name) != (size_t)(num - arg) || strncmp(p.name, arg, num - arg)) continue;
      const float v = parseNum(num);
      if (!valid(p, v)) {
        report(false, p.name, "ngoai khoang ", p.min, " .. ", p.max);
        return true;
      }
      *p.value = v;
      report(true, p.name, "da doi, go save de luu");
      show(i);
      return true;
    }
    report(false, "set", "cach dung: set <ten> <so>; go set de xem ten");
  } else return false;
  return true;
}
