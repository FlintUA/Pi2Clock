#!/usr/bin/env python3
"""Recording script for a G2 voice pack: every file of the pack, numbered, with the text to speak.

The same list serves every voice of a language (male_01, female_01, ...): file names do not
depend on the voice. Messages with variables are assembled by the firmware from these files
(templates); see doc/generations/g2/VOICE.md#language-packs.

Numbers are frozen: the CSV is the register (a file keeps its number, new files get the next
free number, removed numbers are listed in ru-RU_retired.txt and never reused); every run
prints the NEW / CHANGED / REMOVED files, which is the list to record or re-record.

Usage: voice_script.py ru-RU <output.txt> <output.csv> [<tts.txt>]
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

    # 4. Alarms
    sec("БУДИЛЬНИКИ",
        "Сборка: «Будильник четыре | семь | часов | тридцать | минут»; «Будильник два | включён на | "
        "семь | часов | тридцать | минут»; «Следующий будильник | завтра в | семь | часов».",
        [("tokens/words/alarm_%d.wav" % n, "Будильник " + w, "") for n, w in
         enumerate(["один", "два", "три", "четыре", "пять"], 1)] +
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
            ("sound.silent_mode_on", "Тихий режим включён.", ""), ("sound.silent_mode_off", "Тихий режим выключен.", ""),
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


HEADER_RU = """Pi2Clock G2 — сценарий записи голосового пакета ru-RU
=====================================================

Один и тот же список для каждого голоса языка (male_01, female_01, ...): имена файлов от голоса
не зависят. Папка пакета: PI2CLOCK/voices/ru-RU/<голос>/ — путь файла в списке указан от неё,
например voices/ru-RU/male_01/tokens/num/014.wav.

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
- Буква «ё» в тексте важна для ударения: «включён», «завершён», «четвёртое».

Нумерация: NNN  путь  —  текст   [пояснение]
"""


def tts_text(text):
    t = text.replace("Bluetooth", "блютус").replace("Wi-Fi", "вай-фай").rstrip(":")
    t = t[0].upper() + t[1:]
    return t if t.endswith((".", "!", "?")) else t + "."


def main():
    if len(sys.argv) not in (4, 5) or sys.argv[1] != "ru-RU":
        sys.exit("usage: voice_script.py ru-RU <output.txt> <output.csv> [<tts.txt>]")
    csv_path = sys.argv[3]
    # Numbers are frozen (since 2026-11-30, when recording started): the existing CSV is the
    # register. A file keeps its number for good; a new file gets the next free number; a
    # removed file's number is never reused. Changes are reported for re-recording.
    old = {}
    if os.path.exists(csv_path):
        with open(csv_path, encoding="utf-8") as f:
            old = {r["path"]: r for r in csv.DictReader(f)}
    retired = set()
    reg = os.path.join(os.path.dirname(csv_path) or ".", "ru-RU_retired.txt")
    if os.path.exists(reg):
        with open(reg, encoding="utf-8") as f:
            retired = {int(l.split()[0]) for l in f if l.strip() and l[0].isdigit()}
    used = {int(r["no"]) for r in old.values()} | retired
    next_no = max(used, default=0) + 1

    lines = [HEADER_RU]
    rows, seen = [], set()
    added, changed = [], []
    for title, intro, items in ru_sections():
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
            f.write("\n".join("%s. %s" % (r["no"], tts_text(r["text"])) for r in rows) + "\n")
    for no, path, text in added:
        print("NEW      %03d  %s  —  %s" % (no, path, text))
    for no, path, was, text in changed:
        print("CHANGED  %03d  %s  —  %s   (было: %s)" % (no, path, text, was))
    for no, path, text in removed:
        print("REMOVED  %03d  %s  —  %s" % (no, path, text))
    print("%d files, %d new, %d changed, %d removed" % (len(rows), len(added), len(changed), len(removed)))


if __name__ == "__main__":
    main()
