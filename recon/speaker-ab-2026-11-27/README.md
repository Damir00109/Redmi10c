Android (слот A, LineageOS 17, root) — эталонный speaker-путь.
Сняты через `tinymix contents` через ~2 с после старта `tinyplay` тишины
(6 с, stereo, PA `Music`, RX_RX2 Vol 84):

- android-speaker-quiet-mix.txt   — до проигрывания (маршрут выставлен)
- android-speaker-playing-mix.txt — во время проигрывания

Linux-дамп для сравнения снимать в Linux-сессии: `amixer -c 0 contents`.
Вендорный набор: RX_MACRO RX2 MUX=AIF2_PB, RX INT2_1 MIX1 INP0=RX2,
RX INT2_1 INTERP=RX INT2_1 MIX1, AUX_HPF=On, AUX PATH Mode=HP_MODE,
AUX_RDAC=On, aw87xxx_spk_switch=Music, RX_RX2 Vol=84.
LO Switch в вендорном дампе отсутствует — в Linux обязателен.
