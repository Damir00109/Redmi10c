# PDC / carrier configs — что выяснено (2026-12-02)

## Коротко

- Все **312** `mcfg_sw.mbn` лежат **в самом модеме**: раздел `modem_a`
  (`/dev/disk/by-partlabel/modem_a`, vfat) → `/image/modem_pr/mcfg/configs`.
  Это тот же набор, что мы держим в `/lib/firmware`.
- **PDC store** (`qmicli --pdc-list-configs=software`) — это кэш **уже
  активированных** конфигов: 25 штук (SEA/APAC + `tele2_russia` Active). Это не
  «единственные поддерживаемые операторы».
- **Загрузка нового software-конфига через QMI невозможна на этой прошивке:**
  последний чанк `Load Config` возвращает `BundlingNotSupported`. Это не баг
  libqmi: собственный клиент (`tools/pdc-load.c`) воспроизводит то же самое,
  при любом размере чанка (1 КБ/2 КБ/4 КБ/8 КБ и полный файл).
- Неожиданное: если отправить тот же файл с `config_type = PLATFORM (0)`,
  загрузка **проходит** (`remaining=0`), модем парсит описание (`Commercial-MTS`)
  и кладёт его в **platform**-store. Но это не тот тип: carrier-конфиг должен
  быть software. Экспериментальную platform-запись удалили
  (`--pdc-delete-config=platform,<ID>`), store снова пуст.
- `mcfg.tmp` через tqftpserv подавать не нужно: сырой ELF ломает регистрацию,
  пустой/отсутствующий — правильно. Модем сам выбирает конфиг из своего раздела.
- **Tele2 проверен**: SIM → `tele2_russia` Active, регистрация, LTE data.
  Другие операторы (MTS/Beeline/Megafon) физически не проверялись — нужна SIM.

## Что это значит

Наличие 312 конфигов в `modem_a` + автоактивация Tele2 говорит, что механизм
выбора оператора у модема свой (по IIN из SIM), и AP-инжекция не требуется.
Единственный незакрытый вопрос — проверить холодную загрузку с SIM другого
оператора и убедиться, что он так же активирует свой `mcfg_sw` без PDC-load.

## Инструмент

`tools/pdc-load.c` — минимальный QMI PDC-клиент (libqmi + libqrtr-glib):
`--type platform|software`, `--type-raw N`, `--chunk N`, печатает чанки и
ошибку модема. Сборка и запуск описаны в шапке файла. Именно им найдено
поведение platform/software.

## Coverage store (историческая таблица)

В store было 25 конфигов; все ID совпадали с SHA1 файлов дерева
(`tools/pdc-coverage.py`). После экспериментов platform-store очищен.
