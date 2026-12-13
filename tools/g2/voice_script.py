#!/usr/bin/env python3
"""Recording script for a G2 voice pack: every file of the pack, numbered, with the text to speak.

The same list serves every voice of a language (male_01, female_01, ...): file names do not
depend on the voice. Messages with variables are assembled by the firmware from these files
(templates); see doc/generations/g2/VOICE.md#language-packs.

Numbers are frozen: the CSV is the register (a file keeps its number, new files get the next
free number, removed numbers are listed in ru-RU_retired.txt and never reused); every run
prints the NEW / CHANGED / REMOVED files, which is the list to record or re-record.

Usage: voice_script.py ru-RU|de-DE <output.txt> <output.csv> [<tts.txt>]
The optional TTS file has one numbered line per file ("001. Полночь."): capital first letter,
a full stop at the end, Bluetooth and Wi-Fi spelled as spoken, for text-to-speech services.
"""
import csv
import os
import sys

# ---- Russian (ru-RU) -----------------------------------------------------------------------
UNITS = ["ноль", "один", "два", "три", "четыре", "пять", "шесть", "семь", "восемь", "девять",
         "десять", "одиннадцать", "двенадцать", "тринадцать", "четырнадцать", "пятнадцать",
         "шестнадцать", "семнадцать", "восемнадцать", "девятнадцать"]
TENS = {2: "двадцать", 3: "тридцать", 4: "сорок", 5: "пятьдесят", 6: "шестьдесят", 7: "семьдесят",
        8: "восемьдесят", 9: "девяносто"}


def cardinal(n):
    if n < 20:
        return UNITS[n]
    t, u = divmod(n, 10)
    return TENS[t] + ("" if u == 0 else " " + UNITS[u])


ORD_N = ["", "первое", "второе", "третье", "четвёртое", "пятое", "шестое", "седьмое", "восьмое",
         "девятое", "десятое", "одиннадцатое", "двенадцатое", "тринадцатое", "четырнадцатое",
         "пятнадцатое", "шестнадцатое", "семнадцатое", "восемнадцатое", "девятнадцатое", "двадцатое"]
ORD_G = ["", "первого", "второго", "третьего", "четвёртого", "пятого", "шестого", "седьмого",
         "восьмого", "девятого", "десятого", "одиннадцатого", "двенадцатого", "тринадцатого",
         "четырнадцатого", "пятнадцатого", "шестнадцатого", "семнадцатого", "восемнадцатого",
         "девятнадцатого"]
ORD_G_TENS = {2: "двадцатого", 3: "тридцатого", 4: "сорокового", 5: "пятидесятого",
              6: "шестидесятого", 7: "семидесятого", 8: "восьмидесятого", 9: "девяностого"}


def ord_neuter(n):          # 1..31, date: "первое", "двадцать пятое"
    if n <= 20:
        return ORD_N[n]
    if n == 30:
        return "тридцатое"
    t, u = divmod(n, 10)
    return TENS[t] + " " + ORD_N[u]


def ru_sections():
    S = []   # (title, intro, [(path, text, note)])

    def sec(title, intro, items):
        S.append((title, intro, items))

    # 1. Clock: time and date
    sec("ЧАСЫ: ВРЕМЯ И ДАТА",
        "Пример сборки: «Четырнадцать | часов | двадцать пять | минут». "
        "«Понедельник | первое | декабря | две тысячи | двадцать | шестого | года».",
        [("phrases/clock.midnight.wav", "Полночь.", ""),
         ("tokens/words/exactly.wav", "ровно", "«семь часов ровно»"),
         ("tokens/words/two_thousand.wav", "две тысячи", "год: «две тысячи двадцать шестого года»"),
         ("tokens/words/year_2000.wav", "двухтысячного", "год 2000: «двухтысячного года»"),
         ("phrases/clock.time_synced.wav", "Время синхронизировано.", ""),
         ("phrases/clock.sync_failed.wav", "Не удалось синхронизировать время.", ""),
         ("phrases/system.no_valid_time.wav", "Время не установлено.", ""),
         ("phrases/system.time_manual.wav", "Время установлено вручную.", "")])

    # 2. Numbers
    sec("ЧИСЛА (мужской род, именительный падеж)",
        "Часы, количества, громкость, возраст, температура. Читать ровно, как в середине фразы: "
        "«ДВАДЦАТЬ ОДИН час».",
        [("tokens/num/%03d.wav" % n, cardinal(n), "") for n in range(0, 60)] +
        [("tokens/num/%03d.wav" % n, TENS[n // 10], "") for n in (60, 70, 80, 90)] +
        [("tokens/num/%03d.wav" % (h * 100), w, "") for h, w in
         enumerate(["сто", "двести", "триста", "четыреста", "пятьсот", "шестьсот", "семьсот",
                    "восемьсот", "девятьсот"], 1)] +
        [("tokens/num/1000.wav", "тысяча", "давление: «тысяча двенадцать»")])
    sec("ЧИСЛА (женский род) — для минут и секунд",
        "«одна минута», «две минуты» (… двадцать одна минута); «одну минуту» (на одну минуту).",
        [("tokens/num_f/%03d.wav" % n, (TENS[n // 10] + " " if n > 20 else "") + ("одна" if n % 10 == 1 else "две"), "" )
         for n in (1, 2, 21, 22, 31, 32, 41, 42, 51, 52)] +
        [("tokens/num_f_acc/%03d.wav" % n, (TENS[n // 10] + " " if n > 20 else "") + "одну", "винительный: «на … одну минуту»" if n == 1 else "винительный")
         for n in (1, 21, 31, 41, 51)])

    sec("ПОРЯДКОВЫЕ: ЧИСЛО МЕСЯЦА (средний род)",
        "«Понедельник, ПЕРВОЕ декабря».",
        [("tokens/ord_n/%03d.wav" % n, ord_neuter(n), "") for n in range(1, 32)])
    sec("ПОРЯДКОВЫЕ: РОДИТЕЛЬНЫЙ ПАДЕЖ",
        "Год: «две тысячи двадцать ШЕСТОГО года»; дата: «ЧЕТЫРНАДЦАТОГО мая», «двадцать ПЕРВОГО мая».",
        [("tokens/ord_g/%03d.wav" % n, ORD_G[n], "") for n in range(1, 20)] +
        [("tokens/ord_g/%03d.wav" % (t * 10), w, "") for t, w in ORD_G_TENS.items()])

    sec("ДНИ НЕДЕЛИ И МЕСЯЦЫ", "«ПОНЕДЕЛЬНИК, первое ДЕКАБРЯ»; месяцы в родительном падеже.",
        [("tokens/weekday/%d.wav" % i, w, "") for i, w in enumerate(
            ["понедельник", "вторник", "среда", "четверг", "пятница", "суббота", "воскресенье"], 1)] +
        [("tokens/month_g/%02d.wav" % i, w, "") for i, w in enumerate(
            ["января", "февраля", "марта", "апреля", "мая", "июня", "июля", "августа", "сентября",
             "октября", "ноября", "декабря"], 1)])

    sec("ЕДИНИЦЫ", "Читать как окончание фразы средней интонации.",
        [("tokens/units/%s.wav" % f, w, n) for f, w, n in [
            ("hour_1", "час", "один час"), ("hour_2", "часа", "два часа"), ("hour_5", "часов", "пять часов"),
            ("minute_1", "минута", "одна минута"), ("minute_1_acc", "минуту", "на одну минуту"),
            ("minute_2", "минуты", "две минуты"), ("minute_5", "минут", "пять минут"),
            ("second_1", "секунда", "одна секунда"), ("second_1_acc", "секунду", "на одну секунду"),
            ("second_2", "секунды", "две секунды"), ("second_5", "секунд", "пять секунд"),
            ("year_1", "год", "исполняется двадцать один год"), ("year_2", "года", "два года; также «… шестого года»"),
            ("year_5", "лет", "сорок лет"),
            ("percent_1", "процент", "один процент"), ("percent_2", "процента", "два процента"),
            ("percent_5", "процентов", "пять процентов"),
            ("degree_1", "градус", "один градус"), ("degree_2", "градуса", "два градуса"),
            ("degree_5", "градусов", "пять градусов"),
            ("hpa_1", "гектопаскаль", "тысяча один гектопаскаль"), ("hpa_2", "гектопаскаля", "тысяча два гектопаскаля"),
            ("hpa_5", "гектопаскалей", "тысяча двенадцать гектопаскалей")]])

    # 3. Timers (G2: two timers)
    sec("ТАЙМЕРЫ (в G2 два таймера)",
        "Сборка: старт «Первый таймер на | четырнадцать | минут»; конец «Первый таймер на | четырнадцать | "
        "минут | завершён»; «Второй таймер | осталось | две | минуты».",
        [("tokens/words/timer_1.wav", "Первый таймер", ""),
         ("tokens/words/timer_2.wav", "Второй таймер", ""),
         ("tokens/words/timer_1_on.wav", "Первый таймер на", "«… на четырнадцать минут (завершён)»"),
         ("tokens/words/timer_2_on.wav", "Второй таймер на", ""),
         ("tokens/words/finished.wav", "завершён", "конец фразы"),
         ("tokens/words/left_n.wav", "осталось", "«осталось пять минут»"),
         ("tokens/words/left_m.wav", "остался", "«остался один час»"),
         ("tokens/words/left_f.wav", "осталась", "«осталась одна минута»"),
         ("tokens/words/cancelled_m.wav", "отменён", "«Первый таймер отменён»"),
         ("tokens/words/paused_m.wav", "приостановлен", ""),
         ("tokens/words/resumed_m.wav", "продолжен", ""),
         ("tokens/words/acknowledged_m.wav", "подтверждён", ""),
         ("tokens/words/running.wav", "работает", ""),
         ("tokens/words/not_running.wav", "не запущен", ""),
         ("phrases/timer.setup_1.wav", "Настройка первого таймера.", ""),
         ("phrases/timer.setup_2.wav", "Настройка второго таймера.", ""),
         ("phrases/timer.both_running.wav", "Оба таймера уже работают.", ""),
         ("phrases/timer.both_finished.wav", "Оба таймера завершены.", ""),
         ("phrases/timer.time_invalid.wav", "Неверное время таймера.", "")])

    # 3a. Whole phrases instead of pieces (2026-12-10, user: record as much as possible in one piece,
    # pieces never match in intonation). The firmware takes these when present and falls back to the pieces.
    def form(n):
        t, u = n % 100, n % 10
        return 5 if 11 <= t <= 14 else 1 if u == 1 else 2 if 2 <= u <= 4 else 5

    def fem(n):               # 1..59 feminine: одна, две, двадцать одна ...
        u = n % 10
        if n % 100 in (11, 12) or u not in (1, 2):
            return cardinal(n)
        return (TENS[n // 10] + " " if n > 20 else "") + ("одна" if u == 1 else "две")

    HOUR = {1: "час", 2: "часа", 5: "часов"}
    MIN = {1: "минута", 2: "минуты", 5: "минут"}
    SEC = {1: "секунда", 2: "секунды", 5: "секунд"}
    sec("ЦЕЛЫЕ ФРАЗЫ ТАЙМЕРОВ",
        "Каждая фраза — одной записью, обычная законченная интонация. После «запущен» и «продолжен» часы "
        "добавят длительность: «Первый таймер запущен. | Пять минут.»; «Первый таймер продолжен. | Осталось | "
        "пять минут | тридцать секунд.»",
        [("phrases/timer.%d.%s.wav" % (n, ev), "%s таймер %s." % (who, word), "")
         for n, who in ((1, "Первый"), (2, "Второй"))
         for ev, word in (("started", "запущен"), ("paused", "приостановлен"), ("resumed", "продолжен"),
                          ("cancelled", "отменён"), ("finished", "завершён"))])
    sec("ЧИСЛО ВМЕСТЕ СО СЛОВОМ: ЧАСЫ",
        "Одной записью, с продолжением — дальше обычно идут минуты: «Семь часов… | двадцать две минуты.»",
        [("tokens/hours/%02d.wav" % h, cardinal(h) + " " + HOUR[form(h)], "") for h in range(0, 24)])
    sec("ЧИСЛО ВМЕСТЕ СО СЛОВОМ: МИНУТЫ",
        "Одной записью, законченно — чаще всего ими кончается фраза: «Семь часов | двадцать две минуты.» "
        "Для времени и для таймеров.",
        [("tokens/minutes/%02d.wav" % m, fem(m) + " " + MIN[form(m)], "") for m in range(1, 60)])
    sec("ЧИСЛО ВМЕСТЕ СО СЛОВОМ: СЕКУНДЫ",
        "Одной записью, законченно — для таймеров: «Осталось | пять минут | тридцать секунд.»",
        [("tokens/seconds/%02d.wav" % x, fem(x) + " " + SEC[form(x)], "") for x in range(1, 60)])
    sec("РАСШИРЕНИЕ: ВРЕМЯ ПО-РАЗГОВОРНОМУ (позже)",
        "Для настройки «7 вечера» вместо «19 часов» (2026-12-12, ещё не в прошивке): "
        "«Семь часов двадцать две минуты | вечера.» Слово части суток — законченно, в конце фразы.",
        [("tokens/words/part_night.wav", "ночи", "«час ночи», «три часа ночи»"),
         ("tokens/words/part_morning.wav", "утра", "«семь часов утра»"),
         ("tokens/words/part_day.wav", "дня", "«два часа дня»"),
         ("tokens/words/part_evening.wav", "вечера", "«семь часов вечера»"),
         ("phrases/clock.noon.wav", "Полдень.", "пара к «Полночь.» (001)")])

    # 4. Alarms
    sec("БУДИЛЬНИКИ",
        "Сборка: «Будильник четыре | семь | часов | тридцать | минут»; «Будильник два | включён на | "
        "семь | часов | тридцать | минут»; «Следующий будильник | завтра в | семь | часов».",
        [("tokens/words/alarm_%d.wav" % n, "Будильник " + w, "") for n, w in
         enumerate(["один", "два", "три", "четыре", "пять", "шесть", "семь", "восемь", "девять", "десять"], 1)] +
        [("tokens/words/enabled_at.wav", "включён на", ""),
         ("tokens/words/disabled_m.wav", "выключен", ""),
         ("tokens/words/saved_m.wav", "сохранён", ""),
         ("tokens/words/stopped_m.wav", "остановлен", ""),
         ("tokens/words/next_alarm.wav", "Следующий будильник", ""),
         ("tokens/words/today_at.wav", "сегодня в", ""),
         ("tokens/words/tomorrow_at.wav", "завтра в", "")] +
        [("tokens/words/on_weekday_%d.wav" % i, w, "") for i, w in enumerate(
            ["в понедельник в", "во вторник в", "в среду в", "в четверг в", "в пятницу в", "в субботу в",
             "в воскресенье в"], 1)] +
        [("phrases/alarm.none.wav", "Все будильники выключены.", ""),
         ("phrases/alarm.snoozed.wav", "Будильник отложен на три минуты.", ""),
         ("phrases/alarm.missed.wav", "Пропущенный будильник.", "")])

    # 5. Birthdays
    sec("ДНИ РОЖДЕНИЯ",
        "Имена не озвучиваются (показываются на экране). «Исполняется | сорок | лет»; «Ближайший день "
        "рождения | четырнадцатого | мая».",
        [("phrases/birthday.today.wav", "С днём рождения!", "радостно"),
         ("phrases/birthday.tomorrow.wav", "Завтра день рождения.", ""),
         ("tokens/words/turns.wav", "Исполняется", ""),
         ("tokens/words/next_birthday.wav", "Ближайший день рождения", "")])

    # 6. Sound and system
    sec("ЗВУК И СИСТЕМА", "«Громкость | сорок | процентов».",
        [("tokens/words/volume.wav", "Громкость", "")] +
        [("phrases/%s.wav" % e, t, n) for e, t, n in [
            ("sound.enabled", "Звук включён.", ""), ("sound.disabled", "Звук выключен.", ""),
            ("sound.night_mode_on", "Ночной режим включён.", ""), ("sound.night_mode_off", "Ночной режим выключен.", ""),
            ("sound.silent_mode_on", "Тихий режим активирован.", ""), ("sound.silent_mode_off", "Тихий режим деактивирован.", ""),
            ("system.ready", "Часы готовы к работе.", ""), ("system.first_setup", "Первоначальная настройка часов.", ""),
            ("system.language_selected", "Выбран русский язык.", ""), ("system.settings_saved", "Настройки сохранены.", ""),
            ("system.cancelled", "Отменено.", ""), ("system.error", "Ошибка.", ""),
            ("system.reset_confirm", "Подтвердите сброс настроек.", ""),
            ("system.audio_unavailable", "Голосовые сообщения недоступны.", ""),
            ("system.storage_full", "Карта памяти заполнена.", ""),
            ("system.battery_low", "Низкий заряд аккумулятора.", ""),
            ("system.battery_critical", "Аккумулятор почти разряжен.", ""),
            ("system.battery_power", "Работа от аккумулятора.", ""),
            ("system.external_power", "Внешнее питание подключено.", ""),
            ("voice.selected", "Голос выбран.", ""),
            ("voice.preview", "Здравствуйте. Это образец моего голоса.", "приветливо")]])

    # 7. Music
    sec("МУЗЫКА", "«Музыка будет остановлена через | тридцать | минут».",
        [("tokens/words/music_stop_in.wav", "Музыка будет остановлена через", "")] +
        [("phrases/%s.wav" % e, t, "") for e, t in [
            ("music.started", "Воспроизведение музыки."), ("music.stopped", "Воспроизведение остановлено."),
            ("music.paused", "Пауза."), ("music.next", "Следующая композиция."),
            ("music.previous", "Предыдущая композиция."), ("music.shuffle_on", "Случайный порядок."),
            ("music.repeat_one", "Повтор одной композиции."), ("music.normal_order", "Обычный порядок."),
            ("music.empty", "Музыкальные файлы не найдены."), ("music.collection_empty", "Выбранная коллекция пуста."),
            ("music.track_missing", "Выбранная мелодия недоступна.")]])

    # 8. Bluetooth, Wi-Fi, network, updates
    sec("BLUETOOTH, WI-FI, СЕТЬ, ОБНОВЛЕНИЯ",
        "Bluetooth читать «блютус», Wi-Fi — «вай-фай». «Найдено устройств: | три».",
        [("tokens/words/devices_found.wav", "Найдено устройств:", "")] +
        [("phrases/%s.wav" % e, t, "") for e, t in [
            ("bt.connected", "Bluetooth-колонка подключена."), ("bt.disconnected", "Bluetooth-колонка отключена."),
            ("bt.connecting", "Подключение к Bluetooth-колонке."), ("bt.reconnecting", "Повторное подключение к Bluetooth-колонке."),
            ("bt.connection_failed", "Не удалось подключиться к Bluetooth-колонке."),
            ("bt.searching", "Поиск Bluetooth-устройств."), ("bt.no_devices", "Bluetooth-устройства не найдены."),
            ("bt.preferred_saved", "Bluetooth-колонка сохранена."),
            ("bt.output_local", "Звук через встроенный динамик."), ("bt.output_remote", "Звук через Bluetooth-колонку."),
            ("wifi.connected", "Wi-Fi подключён."), ("wifi.connecting", "Подключение к Wi-Fi."),
            ("wifi.disconnected", "Wi-Fi недоступен. Часы работают автономно."),
            ("wifi.ap_enabled", "Точка доступа включена."), ("wifi.ntp_pending", "Ожидание синхронизации времени."),
            ("network.no_internet", "Нет подключения к интернету."),
            ("network.web_started", "Веб-интерфейс доступен."), ("network.web_closed", "Веб-интерфейс отключён."),
            ("ota.checking", "Проверка обновлений."), ("ota.available", "Доступно обновление."),
            ("ota.downloading", "Загрузка обновления."), ("ota.installing", "Установка обновления."),
            ("ota.success", "Обновление установлено."), ("ota.failed", "Не удалось установить обновление."),
            ("ota.rollback", "Возврат к предыдущей версии.")]])

    # 9. Weather and climate (Full option)
    sec("ПОГОДА И КЛИМАТ (вариант Full)",
        "«На улице | минус | пять | градусов»; «В помещении | двадцать два | градуса | влажность | сорок | "
        "процентов»; «Атмосферное давление | тысяча | двенадцать | гектопаскалей»; «Максимальная температура | пять | градусов».",
        [("tokens/words/%s.wav" % f, t, "") for f, t in [
            ("minus", "минус"), ("outside", "На улице"), ("feels_like", "Ощущается как"),
            ("indoor", "В помещении"), ("humidity", "влажность"), ("pressure", "Атмосферное давление"),
            ("rain_probability", "Вероятность осадков"), ("temp_max", "Максимальная температура"),
            ("temp_min", "Минимальная температура"), ("updated_at", "Последнее обновление в")]] +
        [("phrases/weather.%s.wav" % e, t, "") for e, t in [
            ("clear", "Ясно."), ("cloudy", "Облачно."), ("part_cloudy", "Переменная облачность."),
            ("rain", "Дождь."), ("snow", "Снег."), ("thunderstorm", "Гроза."), ("fog", "Туман."),
            ("today_clear", "Сегодня ясно."), ("today_cloudy", "Сегодня облачно."),
            ("today_part_cloudy", "Сегодня переменная облачность."), ("today_rain", "Сегодня дождь."),
            ("today_snow", "Сегодня снег."), ("today_thunderstorm", "Сегодня гроза."), ("today_fog", "Сегодня туман."),
            ("tomorrow_clear", "Завтра ясно."), ("tomorrow_cloudy", "Завтра облачно."),
            ("tomorrow_part_cloudy", "Завтра переменная облачность."), ("tomorrow_rain", "Завтра дождь."),
            ("tomorrow_snow", "Завтра снег."), ("tomorrow_thunderstorm", "Завтра гроза."),
            ("tomorrow_fog", "Завтра туман."),
            ("not_installed", "Датчик температуры не установлен."),
            ("stale", "Данные о погоде устарели."), ("unavailable", "Нет актуальных данных о погоде.")]])

    # 10. Microphone
    sec("МИКРОФОН (позже)", "",
        [("phrases/%s.wav" % e, t, "") for e, t in [
            ("recording.start", "Начинается запись."), ("recording.stopped", "Запись сохранена."),
            ("recording.failed", "Не удалось сохранить запись.")]])
    return S


# ---- German (de-DE) ------------------------------------------------------------------------
DE_UNITS = ["null", "eins", "zwei", "drei", "vier", "fünf", "sechs", "sieben", "acht", "neun", "zehn",
            "elf", "zwölf", "dreizehn", "vierzehn", "fünfzehn", "sechzehn", "siebzehn", "achtzehn",
            "neunzehn"]
DE_TENS = {2: "zwanzig", 3: "dreißig", 4: "vierzig", 5: "fünfzig", 6: "sechzig", 7: "siebzig",
           8: "achtzig", 9: "neunzig"}


def de_cardinal(n):           # 0..99; 1 = "eins" (standalone, after "Uhr")
    if n < 20:
        return DE_UNITS[n]
    t, u = divmod(n, 10)
    return DE_TENS[t] if u == 0 else ("ein" if u == 1 else DE_UNITS[u]) + "und" + DE_TENS[t]


def de_ordinal(n):            # 1..31 nominative after "der": erste, zweite, dritte, ..., einunddreißigste
    special = {1: "erste", 3: "dritte", 7: "siebte", 8: "achte"}
    if n < 20:
        return special.get(n, DE_UNITS[n] + "te")
    return de_cardinal(n) + "ste"


def de_sections():
    S = []

    def sec(title, intro, items):
        S.append((title, intro, items))

    sec("UHR: ZEIT UND DATUM / ЧАСЫ: ВРЕМЯ И ДАТА",
        "Сборка: «Vierzehn | Uhr | fünfundzwanzig»; «Ein | Uhr»; «Montag | der erste | Dezember | "
        "zweitausend | sechsundzwanzig».",
        [("phrases/clock.midnight.wav", "Mitternacht.", ""),
         ("tokens/words/uhr.wav", "Uhr", "«vierzehn Uhr fünfundzwanzig»"),
         ("tokens/words/two_thousand.wav", "zweitausend", "год: «zweitausend | sechsundzwanzig»"),
         ("phrases/clock.time_synced.wav", "Uhrzeit synchronisiert.", ""),
         ("phrases/clock.sync_failed.wav", "Die Uhrzeit konnte nicht synchronisiert werden.", ""),
         ("phrases/system.no_valid_time.wav", "Die Uhrzeit ist nicht eingestellt.", ""),
         ("phrases/system.time_manual.wav", "Uhrzeit manuell eingestellt.", "")])

    sec("ZAHLEN / ЧИСЛА 0–99",
        "Часы, минуты, количества, громкость, возраст, температура. Читать ровно, как в середине фразы.",
        [("tokens/num/%03d.wav" % n, de_cardinal(n), "«zwei Uhr eins»" if n == 1 else "") for n in range(0, 100)] +
        [("tokens/num/%03d.wav" % (h * 100), w, "") for h, w in
         enumerate(["hundert", "zweihundert", "dreihundert", "vierhundert", "fünfhundert", "sechshundert",
                    "siebenhundert", "achthundert", "neunhundert"], 1)] +
        [("tokens/num/1000.wav", "tausend", "давление: «tausend | zwölf»"),
         ("tokens/num_ein/001.wav", "ein", "«ein Uhr», «ein Grad», «ein Jahr»"),
         ("tokens/num_f/001.wav", "eine", "«eine Minute», «eine Stunde», «eine Sekunde»"),
         ("tokens/num_f_dat/001.wav", "einer", "«in einer Minute»")])

    sec("DATUM / ДАТА",
        "«Montag, der erste Dezember»; «Nächster Geburtstag: der vierzehnte Mai».",
        [("tokens/ord_n/%03d.wav" % n, "der " + de_ordinal(n), "") for n in range(1, 32)] +
        [("tokens/weekday/%d.wav" % i, w, "") for i, w in enumerate(
            ["Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag", "Sonntag"], 1)] +
        [("tokens/month/%02d.wav" % i, w, "") for i, w in enumerate(
            ["Januar", "Februar", "März", "April", "Mai", "Juni", "Juli", "August", "September", "Oktober",
             "November", "Dezember"], 1)])

    sec("EINHEITEN / ЕДИНИЦЫ", "",
        [("tokens/units/%s.wav" % f, w, n) for f, w, n in [
            ("hour_1", "Stunde", "eine Stunde"), ("hour_n", "Stunden", "zwei Stunden"),
            ("minute_1", "Minute", "eine Minute"), ("minute_n", "Minuten", "vierzehn Minuten"),
            ("second_1", "Sekunde", "eine Sekunde"), ("second_n", "Sekunden", "fünf Sekunden"),
            ("years_old_1", "Jahr alt", "wird ein Jahr alt"), ("years_old_n", "Jahre alt", "wird vierzig Jahre alt"),
            ("percent", "Prozent", "vierzig Prozent"), ("degree", "Grad", "fünf Grad"),
            ("hpa", "Hektopascal", "tausend zwölf Hektopascal")]])

    sec("TIMER / ТАЙМЕРЫ (в G2 два таймера)",
        "Старт «Timer eins auf | vierzehn | Minuten | gestellt»; конец «Timer eins über | vierzehn | Minuten | "
        "ist abgelaufen»; «Timer zwei | noch | zwei | Minuten».",
        [("tokens/words/timer_1.wav", "Timer eins", ""),
         ("tokens/words/timer_2.wav", "Timer zwei", ""),
         ("tokens/words/timer_1_on.wav", "Timer eins auf", ""),
         ("tokens/words/timer_2_on.wav", "Timer zwei auf", ""),
         ("tokens/words/set.wav", "gestellt", "конец фразы"),
         ("tokens/words/timer_1_over.wav", "Timer eins über", ""),
         ("tokens/words/timer_2_over.wav", "Timer zwei über", ""),
         ("tokens/words/finished.wav", "ist abgelaufen", "конец фразы"),
         ("tokens/words/left.wav", "noch", "«Timer zwei, noch zwei Minuten»"),
         ("tokens/words/cancelled.wav", "abgebrochen", ""),
         ("tokens/words/paused.wav", "angehalten", ""),
         ("tokens/words/resumed.wav", "fortgesetzt", ""),
         ("tokens/words/acknowledged.wav", "bestätigt", ""),
         ("tokens/words/running.wav", "läuft", ""),
         ("tokens/words/not_running.wav", "ist nicht gestartet", ""),
         ("phrases/timer.setup_1.wav", "Timer eins einstellen.", ""),
         ("phrases/timer.setup_2.wav", "Timer zwei einstellen.", ""),
         ("phrases/timer.both_running.wav", "Beide Timer laufen bereits.", ""),
         ("phrases/timer.both_finished.wav", "Beide Timer sind abgelaufen.", ""),
         ("phrases/timer.time_invalid.wav", "Ungültige Timerdauer.", "")])

    # Whole phrases and "number + word" in one recording, as in ru-RU since 2026-12-10 (pieces never
    # match in intonation); added to de-DE on 2026-12-13. The firmware takes them when present.
    sec("GANZE TIMER-SÄTZE / ЦЕЛЫЕ ФРАЗЫ ТАЙМЕРОВ",
        "Каждая фраза — одной записью, законченно. После «gestartet» и «fortgesetzt» часы добавят длительность: "
        "«Timer eins gestartet. | Fünf Minuten.»; «Timer eins fortgesetzt. | Noch | fünf Minuten | dreißig Sekunden.»",
        [("phrases/timer.%d.%s.wav" % (n, ev), "Timer %s %s." % (who, word), "")
         for n, who in ((1, "eins"), (2, "zwei"))
         for ev, word in (("started", "gestartet"), ("paused", "angehalten"), ("resumed", "fortgesetzt"),
                          ("cancelled", "abgebrochen"), ("finished", "ist abgelaufen"))])
    sec("UHRZEIT: STUNDE MIT «UHR» / ВРЕМЯ: ЧАС ВМЕСТЕ С «UHR»",
        "Одной записью, с продолжением — дальше обычно идут минуты: «Sieben Uhr… | zweiundzwanzig.» "
        "Ровно в час: «Sieben Uhr.» — та же запись.",
        [("tokens/hours/%02d.wav" % h, ("ein" if h == 1 else de_cardinal(h)) + " Uhr", "") for h in range(0, 24)] +
        [("tokens/words/exactly.wav", "genau", "перед часом: «genau | sieben Uhr» (настройка «ровно»)")])
    sec("DAUER: ZAHL MIT WORT / ДЛИТЕЛЬНОСТЬ: ЧИСЛО ВМЕСТЕ СО СЛОВОМ",
        "Для таймеров, одной записью, законченно: «Noch | fünf Minuten | dreißig Sekunden.»; "
        "«Timer eins gestartet. | Eine Stunde | zehn Minuten.»",
        [("tokens/hours_dur/%02d.wav" % h, ("eine Stunde" if h == 1 else de_cardinal(h) + " Stunden"), "")
         for h in range(1, 24)] +
        [("tokens/minutes/%02d.wav" % m, ("eine Minute" if m == 1 else de_cardinal(m) + " Minuten"), "")
         for m in range(1, 60)] +
        [("tokens/seconds/%02d.wav" % x, ("eine Sekunde" if x == 1 else de_cardinal(x) + " Sekunden"), "")
         for x in range(1, 60)])

    sec("WECKER / БУДИЛЬНИКИ",
        "«Wecker vier | sieben | Uhr | dreißig»; «Wecker zwei | aktiviert | sieben | Uhr | dreißig»; "
        "«Nächster Wecker | morgen um | sieben | Uhr».",
        [("tokens/words/alarm_%d.wav" % n, "Wecker " + w, "") for n, w in
         enumerate(["eins", "zwei", "drei", "vier", "fünf", "sechs", "sieben", "acht", "neun", "zehn"], 1)] +
        [("tokens/words/enabled.wav", "aktiviert", "«Wecker zwei aktiviert, sieben Uhr dreißig»"),
         ("tokens/words/disabled.wav", "deaktiviert", ""),
         ("tokens/words/saved.wav", "gespeichert", ""),
         ("tokens/words/stopped.wav", "gestoppt", ""),
         ("tokens/words/next_alarm.wav", "Nächster Wecker", ""),
         ("tokens/words/today_at.wav", "heute um", ""),
         ("tokens/words/tomorrow_at.wav", "morgen um", "")] +
        [("tokens/words/on_weekday_%d.wav" % i, "am " + w + " um", "") for i, w in enumerate(
            ["Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag", "Sonntag"], 1)] +
        [("phrases/alarm.none.wav", "Alle Wecker sind ausgeschaltet.", ""),
         ("phrases/alarm.snoozed.wav", "Wecker um drei Minuten verschoben.", ""),
         ("phrases/alarm.missed.wav", "Verpasster Wecker.", "")])

    sec("GEBURTSTAGE / ДНИ РОЖДЕНИЯ",
        "Имена не озвучиваются. «Wird | vierzig | Jahre alt»; «Nächster Geburtstag | der vierzehnte | Mai».",
        [("phrases/birthday.today.wav", "Alles Gute zum Geburtstag!", "радостно"),
         ("phrases/birthday.tomorrow.wav", "Morgen ist ein Geburtstag.", ""),
         ("tokens/words/turns.wav", "Wird", "«Wird vierzig Jahre alt»"),
         ("tokens/words/next_birthday.wav", "Nächster Geburtstag", "")])

    sec("TON UND SYSTEM / ЗВУК И СИСТЕМА", "«Lautstärke | vierzig | Prozent».",
        [("tokens/words/volume.wav", "Lautstärke", "")] +
        [("phrases/%s.wav" % e, t, n) for e, t, n in [
            ("sound.enabled", "Ton eingeschaltet.", ""), ("sound.disabled", "Ton ausgeschaltet.", ""),
            ("sound.night_mode_on", "Nachtmodus eingeschaltet.", ""), ("sound.night_mode_off", "Nachtmodus ausgeschaltet.", ""),
            ("sound.silent_mode_on", "Lautlos-Modus eingeschaltet.", ""), ("sound.silent_mode_off", "Lautlos-Modus ausgeschaltet.", ""),
            ("system.ready", "Die Uhr ist bereit.", ""), ("system.first_setup", "Ersteinrichtung der Uhr.", ""),
            ("system.language_selected", "Deutsch ausgewählt.", ""), ("system.settings_saved", "Einstellungen gespeichert.", ""),
            ("system.cancelled", "Abgebrochen.", ""), ("system.error", "Fehler.", ""),
            ("system.reset_confirm", "Bitte das Zurücksetzen der Einstellungen bestätigen.", ""),
            ("system.audio_unavailable", "Sprachansagen sind nicht verfügbar.", ""),
            ("system.storage_full", "Die Speicherkarte ist voll.", ""),
            ("system.battery_low", "Akku schwach.", ""),
            ("system.battery_critical", "Akku fast leer.", ""),
            ("system.battery_power", "Betrieb mit Akku.", ""),
            ("system.external_power", "Externe Stromversorgung angeschlossen.", ""),
            ("voice.selected", "Stimme ausgewählt.", ""),
            ("voice.preview", "Hallo. Das ist eine Probe meiner Stimme.", "приветливо")]])

    sec("MUSIK / МУЗЫКА", "«Musik stoppt in | dreißig | Minuten»; «Musik stoppt in | einer | Minute».",
        [("tokens/words/music_stop_in.wav", "Musik stoppt in", "")] +
        [("phrases/%s.wav" % e, t, "") for e, t in [
            ("music.started", "Musikwiedergabe."), ("music.stopped", "Wiedergabe gestoppt."),
            ("music.paused", "Pause."), ("music.next", "Nächster Titel."),
            ("music.previous", "Vorheriger Titel."), ("music.shuffle_on", "Zufällige Reihenfolge."),
            ("music.repeat_one", "Einen Titel wiederholen."), ("music.normal_order", "Normale Reihenfolge."),
            ("music.empty", "Keine Musikdateien gefunden."), ("music.collection_empty", "Die ausgewählte Sammlung ist leer."),
            ("music.track_missing", "Der ausgewählte Titel ist nicht verfügbar.")]])

    sec("BLUETOOTH, WLAN, NETZWERK, UPDATES", "«Gefundene Geräte: | drei».",
        [("tokens/words/devices_found.wav", "Gefundene Geräte:", "")] +
        [("phrases/%s.wav" % e, t, "") for e, t in [
            ("bt.connected", "Bluetooth-Lautsprecher verbunden."), ("bt.disconnected", "Bluetooth-Lautsprecher getrennt."),
            ("bt.connecting", "Verbindung mit dem Bluetooth-Lautsprecher."),
            ("bt.reconnecting", "Erneute Verbindung mit dem Bluetooth-Lautsprecher."),
            ("bt.connection_failed", "Verbindung mit dem Bluetooth-Lautsprecher fehlgeschlagen."),
            ("bt.searching", "Suche nach Bluetooth-Geräten."), ("bt.no_devices", "Keine Bluetooth-Geräte gefunden."),
            ("bt.preferred_saved", "Bluetooth-Lautsprecher gespeichert."),
            ("bt.output_local", "Ton über den eingebauten Lautsprecher."),
            ("bt.output_remote", "Ton über den Bluetooth-Lautsprecher."),
            ("wifi.connected", "WLAN verbunden."), ("wifi.connecting", "Verbindung mit dem WLAN."),
            ("wifi.disconnected", "WLAN nicht verfügbar. Die Uhr läuft ohne Netzwerk weiter."),
            ("wifi.ap_enabled", "Zugangspunkt eingeschaltet."), ("wifi.ntp_pending", "Warten auf die Zeitsynchronisierung."),
            ("network.no_internet", "Keine Internetverbindung."),
            ("network.web_started", "Weboberfläche verfügbar."), ("network.web_closed", "Weboberfläche ausgeschaltet."),
            ("ota.checking", "Suche nach Updates."), ("ota.available", "Update verfügbar."),
            ("ota.downloading", "Update wird heruntergeladen."), ("ota.installing", "Update wird installiert."),
            ("ota.success", "Update installiert."), ("ota.failed", "Das Update konnte nicht installiert werden."),
            ("ota.rollback", "Rückkehr zur vorherigen Version.")]])

    sec("WETTER UND RAUMKLIMA / ПОГОДА (вариант Full)",
        "«Draußen | minus | fünf | Grad»; «Innen | zweiundzwanzig | Grad | Luftfeuchtigkeit | vierzig | Prozent»; "
        "«Luftdruck | tausend | zwölf | Hektopascal»; «Höchsttemperatur | fünf | Grad».",
        [("tokens/words/%s.wav" % f, t, "") for f, t in [
            ("minus", "minus"), ("outside", "Draußen"), ("feels_like", "Gefühlt"),
            ("indoor", "Innen"), ("humidity", "Luftfeuchtigkeit"), ("pressure", "Luftdruck"),
            ("rain_probability", "Regenwahrscheinlichkeit"), ("temp_max", "Höchsttemperatur"),
            ("temp_min", "Tiefsttemperatur"), ("updated_at", "Zuletzt aktualisiert um")]] +
        [("phrases/weather.%s.wav" % e, t, "") for e, t in [
            ("clear", "Klar."), ("cloudy", "Bewölkt."), ("part_cloudy", "Teilweise bewölkt."),
            ("rain", "Regen."), ("snow", "Schnee."), ("thunderstorm", "Gewitter."), ("fog", "Nebel."),
            ("today_clear", "Heute klar."), ("today_cloudy", "Heute bewölkt."),
            ("today_part_cloudy", "Heute teilweise bewölkt."), ("today_rain", "Heute Regen."),
            ("today_snow", "Heute Schnee."), ("today_thunderstorm", "Heute Gewitter."), ("today_fog", "Heute Nebel."),
            ("tomorrow_clear", "Morgen klar."), ("tomorrow_cloudy", "Morgen bewölkt."),
            ("tomorrow_part_cloudy", "Morgen teilweise bewölkt."), ("tomorrow_rain", "Morgen Regen."),
            ("tomorrow_snow", "Morgen Schnee."), ("tomorrow_thunderstorm", "Morgen Gewitter."),
            ("tomorrow_fog", "Morgen Nebel."),
            ("not_installed", "Kein Temperatursensor eingebaut."),
            ("stale", "Die Wetterdaten sind veraltet."), ("unavailable", "Keine aktuellen Wetterdaten.")]])

    sec("MIKROFON / МИКРОФОН (позже)", "",
        [("phrases/%s.wav" % e, t, "") for e, t in [
            ("recording.start", "Aufnahme beginnt."), ("recording.stopped", "Aufnahme gespeichert."),
            ("recording.failed", "Die Aufnahme konnte nicht gespeichert werden.")]])
    return S


HEADER = """Pi2Clock G2 — сценарий записи голосового пакета {lang}
=====================================================

Один и тот же список для каждого голоса языка (male_01, female_01, ...): имена файлов от голоса
не зависят. Папка пакета: PI2CLOCK/voices/{lang}/<голос>/ — путь файла в списке указан от неё,
например voices/{lang}/male_01/tokens/num/014.wav.

Формат: WAV, 44,1 кГц, 16 бит, моно. Исходники лучше хранить отдельно (48 кГц / 24 бит).
Номер закреплён за файлом навсегда (с 30.11.2026): при правках списка новые файлы получают
следующие свободные номера, удалённые номера не используются повторно. Прошивка ищет файлы
по пути, номер — для записи и нарезки. Список изменений к перезаписи присылается отдельно.

Как записывать
- phrases/ — целые фразы: обычная интонация законченного предложения.
- tokens/ — слова и числа, из которых прошивка собирает фразы: ровная, спокойная интонация,
  как в середине предложения, без понижения в конце и без вопросительной интонации.
  Примеры сборки даны в начале каждого раздела — полезно прочитать пример целиком и
  произнести слово так же, как оно звучит в нём.
- Одинаковая громкость, темп и расстояние до микрофона для всех файлов.
- Тишину в начале и в конце обрезать (оставить 10–20 мс), короткое затухание на краях.
- Пик не выше −1 дБ; без сильного шумоподавления (делает голос глухим).
{extra}
Нумерация: NNN  путь  —  текст   [пояснение]
"""


def tts_text(text, lang):
    t = text.rstrip(":")
    if lang == "ru-RU":
        t = t.replace("Bluetooth", "блютус").replace("Wi-Fi", "вай-фай")
    t = t[0].upper() + t[1:]
    return t if t.endswith((".", "!", "?")) else t + "."


def main():
    if len(sys.argv) not in (4, 5) or sys.argv[1] not in LANGS:
        sys.exit("usage: voice_script.py ru-RU|de-DE <output.txt> <output.csv> [<tts.txt>]")
    lang = sys.argv[1]
    sections_fn, extra = LANGS[lang]
    csv_path = sys.argv[3]
    # Numbers are frozen (since 2026-11-30, when recording started): the existing CSV is the
    # register. A file keeps its number for good; a new file gets the next free number; a
    # removed file's number is never reused. Changes are reported for re-recording.
    old = {}
    if os.path.exists(csv_path):
        with open(csv_path, encoding="utf-8") as f:
            old = {r["path"]: r for r in csv.DictReader(f)}
    retired = set()
    reg = os.path.join(os.path.dirname(csv_path) or ".", lang + "_retired.txt")
    if os.path.exists(reg):
        with open(reg, encoding="utf-8") as f:
            retired = {int(l.split()[0]) for l in f if l.strip() and l[0].isdigit()}
    used = {int(r["no"]) for r in old.values()} | retired
    next_no = max(used, default=0) + 1

    lines = [HEADER.format(lang=lang, extra=extra)]
    rows, seen = [], set()
    added, changed = [], []
    for title, intro, items in sections_fn():
        lines += ["", "== " + title + " =="] + ([intro] if intro else []) + [""]
        for path, text, note in items:
            assert path not in seen, path
            seen.add(path)
            if path in old:
                no = int(old[path]["no"])
                if old[path]["text"] != text:
                    changed.append((no, path, old[path]["text"], text))
            else:
                no, next_no = next_no, next_no + 1
                if old:
                    added.append((no, path, text))
            lines.append("%03d  %-38s —  %s%s" % (no, path, text, "   [" + note + "]" if note else ""))
            rows.append({"no": "%03d" % no, "path": path, "text": text, "note": note, "section": title})
    removed = sorted((int(r["no"]), p, r["text"]) for p, r in old.items() if p not in seen)
    lines += ["", "Всего файлов: %d" % len(rows)]
    with open(sys.argv[2], "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    with open(csv_path, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=["no", "path", "text", "note", "section"], lineterminator="\n")
        w.writeheader()
        w.writerows(rows)
    if removed:
        with open(reg, "a", encoding="utf-8", newline="\n") as f:
            for no, path, text in removed:
                f.write("%03d  %s  —  %s\n" % (no, path, text))
    if len(sys.argv) == 5:
        with open(sys.argv[4], "w", encoding="utf-8", newline="\n") as f:
            # by number: files added later come at the end, so a new batch is one block of lines
            f.write("\n".join("%s. %s" % (r["no"], tts_text(r["text"], lang))
                              for r in sorted(rows, key=lambda r: int(r["no"]))) + "\n")
    for no, path, text in added:
        print("NEW      %03d  %s  —  %s" % (no, path, text))
    for no, path, was, text in changed:
        print("CHANGED  %03d  %s  —  %s   (было: %s)" % (no, path, text, was))
    for no, path, text in removed:
        print("REMOVED  %03d  %s  —  %s" % (no, path, text))
    print("%d files, %d new, %d changed, %d removed" % (len(rows), len(added), len(changed), len(removed)))


LANGS = {
    "ru-RU": (ru_sections, "- Буква «ё» в тексте важна для ударения: «включён», «завершён», «четвёртое».\n"),
    "de-DE": (de_sections, "- Немецкие тексты — обычное литературное произношение (Hochdeutsch); «Bluetooth»\n"
                           "  по-английски, «WLAN» — «вэ-лан».\n"),
}


if __name__ == "__main__":
    main()
