# PDC carrier configs — что реально в модеме (2026-12-02)

Модем выбирает carrier-конфиг из своего **PDC store** (EFS). Дерево
`mcfg_sw` в `/lib/firmware` — это лишь исходники, которые никто не загружает
автоматически: `mcfg.tmp` модему не подаётся (подача сырого MBN ломает
регистрацию), а `PDC load config` прошивка отвергает
(`BundlingNotSupported`).

Проверка: `qmicli -d qrtr://0 --pdc-list-configs=software` + сопоставление
по размеру и SHA1 с деревом (`tools/pdc-coverage.py`).

## Итог

- PDC store: **25** конфигов — все, кроме одного, из региона **SEA/APAC**
  (Малайзия, Сингапур, Таиланд, Вьетнам, Индонезия, Тайвань, Гонконг,
  Филиппины, Мьянма) плюс **tele2_russia** (Active).
- Дерево `mcfg_sw`: **312** файлов, из них **287** не загружены в store.
- Российские конфиги в store: только **Tele2**. MTS, Beeline, Megafon,
  Motiv, Sberbank лежат в дереве, но не в store.
- Все 25 ID в store совпали с файлами дерева по SHA1 — значит ID PDC это
  просто SHA1 файла, и сопоставление корректно.

## Почему нельзя просто залить остальные

| Путь | Результат |
|---|---|
| `qmicli --pdc-load-config` | segfault (баг libqmi 1.38: `g_free()` на буфере `GMappedFile`, строка 1130 `qmicli-pdc.c`) |
| свой `rain-pdc-tool` (libqmi PDC load, корректный SHA1) | модем отвечает `BundlingNotSupported` |
| `mcfg.tmp` через tqftpserv | сырой `mcfg_sw.mbn` ломает регистрацию (`not-registered-searching`) — это не тот формат |
| пустой/отсутствующий `mcfg.tmp` | модем использует PDC store — текущее рабочее состояние |

Вывод: эта прошивка модема не принимает одиночную PDC-загрузку. Полный набор
конфигов требует вендорского PDC-bundle/MCFG-пути (или QMI-трейса Android
qcril с реальной SIM другого оператора).

## Таблица store

Staged tree: 312 mcfg_sw.mbn files, 25 in store, 287 staged-only

| # | Status | Size | Description | Store ID | Tree path | Match |
|---|---|---|---|---|---|---|
| 1 | Active | 50836 | tele2_russia | `d7f0d4fe593edb513d2f4e36a43e7f70efddc1e6` | `generic/russia/tele2/commerci` | SHA1 |
| 2 | Inactive | 48376 | YTL_Commercial | `9d81caba12d38e3fc15574d6779d090530a4ae3e` | `generic/sea/ytl/commerci` | SHA1 |
| 3 | Inactive | 47452 | XL_Commercial | `c69a3fb5264c09cdb248947060beefcba2d3f3a8` | `generic/sea/xl/commerci` | SHA1 |
| 4 | Inactive | 47116 | Vinaphone_vietnam_Commercial | `c5c8633e0304b5cfb106bdbdf0b0e22ed01a14b8` | `generic/sea/vinaphon/commerci/vietnam` | SHA1 |
| 5 | Inactive | 47920 | Viettel_Vietnam_Commercial | `e7431138c80dcff995737f447430e9e6f9794082` | `generic/sea/viettel/commerci/vietnam` | SHA1 |
| 6 | Inactive | 50200 | UMobile_Commercial_Malaysia | `e6b890d821f89880cc2fd2acc8b77c29ab38984e` | `generic/sea/umobile/commerci/malaysia` | SHA1 |
| 7 | Inactive | 41992 | TStar_Taiwan_Commercial | `5c290ce44ad7a4f2140f7a0263d3ba7dded805b8` | `generic/sea/tstar/commerci/tw` | SHA1 |
| 8 | Inactive | 48896 | Truemove_VoLTE_Commercial | `4345d3fa445d6b3994ec9b0e35e32b76c7c8d3a3` | `generic/sea/truemove/commerci/volte` | SHA1 |
| 9 | Inactive | 48468 | TaiwanMobile_Commercial | `b3ca193c5c64ff941984bbfc6c0e57626e7d1293` | `generic/sea/tm/commerci` | SHA1 |
| 10 | Inactive | 49088 | Commercial-Telkomsel | `514c014467869f84467360784698cb2b9e0e3e4e` | `generic/sea/telkomse/commerci` | SHA1 |
| 11 | Inactive | 47664 | StarHub_Singapore_Commercial | `ec9f181f241caeff2fcb5ebd52af3984c73323d4` | `generic/sea/starhub/commerci/sg` | SHA1 |
| 12 | Inactive | 47416 | Smart-PH | `b664e8fe86648416332e5d64001771a96c6f8b00` | `generic/sea/smart_ph/commerci` | SHA1 |
| 13 | Inactive | 47528 | SmarTone_HongKong_Commercial | `be271298519709d943d558c9640cedb883ce4b27` | `generic/sea/smartone/commerci/hk` | SHA1 |
| 14 | Inactive | 49648 | SmartFren_VoWiFi_Commercial | `59fae9d7cdd01e6f56bdd8ee517fcbf947f19aa7` | `generic/sea/smartfre/commerci/vowifi` | SHA1 |
| 15 | Inactive | 47612 | Smart_Commercial | `ef76bde772af4cad09a62a803b455f62d24c37b9` | `generic/sea/smart/commerci` | SHA1 |
| 16 | Inactive | 49616 | Singtel_Commercial | `967b1daed075f9de7a56e2e4c37f2cc7dd1d807c` | `generic/sea/singtel/commerci/singapor` | SHA1 |
| 17 | Inactive | 54956 | Seatel | `04075a5d9829979baa66b85f88f5eee7ed423929` | `generic/sea/seatel/commerci` | SHA1 |
| 18 | Inactive | 49188 | NT_Thailand | `8dd74f162ddbd12ebf8c7490b1a82741a7a82daf` | `generic/sea/nt/commerci/thailand` | SHA1 |
| 19 | Inactive | 46992 | P1_Commercial_Malaysia | `44a79c9f8c6200c3e7ebbd4493210df1194ccac7` | `generic/sea/p1/commerci/malaysia` | SHA1 |
| 20 | Inactive | 47692 | Mytel_Commercial | `3cf8ee9174c3a2689b6b4b433b44ac235c230c05` | `generic/sea/mytel/commerci/myanmar` | SHA1 |
| 21 | Inactive | 46312 | MPT_myanmar | `e02c92b5fc8715d080ef843b055ad896d90e90a3` | `generic/sea/mpt/commerci/myanmar` | SHA1 |
| 22 | Inactive | 47972 | Metfone | `23c4fca4f8bc6375cfcaad77cf044a63eb46eb5a` | `generic/sea/metfone/commerci` | SHA1 |
| 23 | Inactive | 45728 | Maxis_Malaysia_Commercial | `2552d8324f5b39cf262a76f4974a359534657d70` | `generic/sea/maxis/commerci/malaysia` | SHA1 |
| 24 | Inactive | 49732 | M1_Singapore_Commercial | `83f4e1808bb14f89918d0e4396c81e78c9a97240` | `generic/sea/m1/commerci/sg` | SHA1 |
| 25 | Inactive | 47408 | Indosat_Comm | `8cc8792b2b2ec01dab2280b59c2be7d988924ee2` | `generic/sea/indosat/commerci` | SHA1 |

Staged-only by region: af=3, apac=19, aunz=3, china=25, common=3, eu=131, korea=4, latam=36, mea=18, mexico=2, na=18, russia=6, sa=1, sea=16, test=2

## Как перепроверить

```bash
qmicli -d qrtr://0 --pdc-list-configs=software > /tmp/pdc.txt
tools/pdc-coverage.py --list /tmp/pdc.txt --tree initramfs/lib/firmware/qcom/sm6225/modem_pr/mcfg/configs/mcfg_sw
```
