# Находки с UnknownCheats — CS2 external (декабрь 2026)

> Documentation status, 2026-12-11: this is a historical research snapshot,
> not the current runtime contract or an authorization source. The earlier
> project-wide read-only scope quoted below has been superseded: the optional
> Skins parameter writer and experimental Butterfly model path can mutate the
> target, while the telemetry attachment remains read-only. Current behavior
> and limits are documented in [README.md](README.md#skins),
> [Structure.md](Structure.md#skins), and [docs/butterfly.md](docs/butterfly.md).
> Historical forum claims, links and protection conclusions were not revalidated
> in this documentation update. Other research mechanisms are not made part of
> the implementation by this scope change.

> Проверено в браузере **10.12.2026**. Ключевые ссылки ниже открываются.
> Область файла: **только внешние читы** — отдельный процесс, overlay, доступ к памяти через handle или драйвер. Внутренние DLL/хуки, DMA и Faceit в файл не входят.
> Historical project scope (superseded): проект `cs2overlay` считался **read-only external**; разделы про запись памяти и write-based skinchanger'ы были справочными.
> Даты — даты постов. Оффсеты и сигнатуры — снимок на момент поста; на 10.12.2026 они могли измениться. Мнения форума помечены как мнения, а не официальная информация Valve.

---

## 0. Термины и границы

- **external** — чит живёт отдельным процессом, рисует overlay и читает/пишет память `cs2.exe` через handle, syscall или драйвер. Внутрь игры DLL не грузится.
- **read-only external** — только `OpenProcess` + `ReadProcessMemory`/`NtReadVirtualMemory`. Наш проект.
- **write-based external** — тот же отдельный процесс, но с `WriteProcessMemory`, `CreateRemoteThread` или вызовом функций игры. Формально external, фактически уже не read-only.
- **internal** — DLL/хук внутри `cs2.exe`. В этом файле не рассматривается.
- **VAC live / VACnet** — серверная поведенческая оценка usercmd. **Classic VAC** — отдельная usermode-проверка целостности.
- **«external» не равно «безопасный»**: VAC live ловит поведение, а не только доступ к памяти. Read-only снижает поверхность classic VAC, но не делает игру неуязвимой.

---

## 1. VAC / VACnet / VAC live в декабре 2026

### 1.1. Как устроено

Источник: [VACnet Latest Update — July 2026](https://www.unknowncheats.me/forum/counter-strike-2-a/780963-vacnet-update-july-2026-scores.html) (пост #1, xdvlhd; страница 2 — 21.11.2026)

- **VACnet — server-side behavioral model.** Не сканирует память и модули; оценивает поток usercmd после того, как клиент его сериализовал и отправил.
- **Classic VAC — отдельная usermode integrity system.** 7- и 31-дневные cooldown'ы приходят от VACnet.
- **29.07.2026** закрыт последний надёжный client-side способ обхода: порча/опустошение subtick input history. После патча модель оценивает любые валидные пакеты, дошедшие до сервера.
- **«VAC live» — это server-side cooldown/ban, а не kernel-сканер.** Поэтому чтение памяти ring3/ring0/ring-1 и запись материалов chams — не то, что VAC live проверяет в первую очередь. Classic VAC при этом остаётся отдельной проверкой.

### 1.2. Что повышает score

- Баллистические snap'ы углов при захвате цели.
- Почти нулевая variance мыши при трекинге.
- Reaction time <100 ms без микрокоррекций.
- Идеальные one-step lock'и без overshoot.
- History, не совпадающая с основными углами, или неполная history.

### 1.3. Что, по словам автора треда, снижает риск

- **Переписывать live usercmd до сериализации:** найти command ring, каждый тик читать текущие углы, ограничивать шаг ~4–6°, добавлять layered noise, писать обратно. Это требует записи в память и конфликтует с read-only.
- **Настройки аима:** smoothing ≥6–7 (11 — комфортно), FOV ≤5° (лучше dynamic), target-switch delay.
- **Триггер:** задержка ≥150–250 ms; не стрелять в тот же тик, что и захват.
- **Ограничить wallbang/prefire.**
- **Оставаться external:** classic VAC «слеп» к чистому чтению, но для humanization нужны записи в usercmd ring. Без записи остаются только настройки аима/триггера и человеческие тайминги.
- **Обновления билдов:** 26598758 (11.11.2026, 1.41.9.7) и 26738309 (17.11.2026, 1.41.9.8) — без изменений AC/networking/VACnet telemetry. На 21.11.2026 в треде: «same logic, nothing new».

### 1.4. Open-source playstyle detector: конкретные пороги

Источник: [Playstyle-based cheater detection for External Memory-Reading](https://www.unknowncheats.me/forum/counter-strike-2-a/781944-playstyle-based-cheater-detection-external-memory-reading.html) (open-source C++, 2026)

Это **не VACnet**, а публичный детектор, который показывает, какие признаки реально считаются. VACnet, вероятно, использует похожие.

| Константа | Значение | Что означает |
|---|---:|---|
| `k_track_glue_deg` | `0.40` | «приклеенный» трекинг: удержание crosshair <0.4° на движущейся цели |
| `k_track_min_seconds` | `1.6` | столько секунд должен держаться glue, чтобы сработать |
| `k_trigger_reaction_max_s` | `0.090` | acquire-to-shot <90 ms — подозрительно |
| `k_human_reaction_floor_s` | `0.130` | человеческий пол реакции |
| `k_trigger_acquire_deg` | `1.5` | узкий конус захвата для триггера |
| `k_aimbot_snap_rate_dps` | `1500` | snap в deg/sec; frame hitch не маскирует |
| `k_aimbot_land_deg` | `0.90` | «идеальная» посадка на цель |
| `k_aimbot_from_deg` | `20` | стартовый угол для оценки snap'а |
| `k_wall_aim_deg` | `1.05` | удержание аима на враге через стену |
| `k_wall_snap_from_deg` | `18` | snap через стену |
| `k_wall_min_dist` | `480` | минимальная дистанция для wall-aim проверки |

- **Aimbot:** snap'ы в deg/sec плюс glued tracking. Ловит даже humanized/smoothed аимботы без видимого snap'а.
- **Triggerbot:** acquire-to-shot <90 ms, с исключением spray transfer и узким конусом 1.5°.
- **ESP/wallhack:** удержание аима на враге через стену с учётом «тишины» цели (нельзя легитимно трекать тихого игрока через стену), pre-peek shots.
- **Adaptive layer:** flick speed, reaction time и aim error каждого игрока EMA'ятся и z-score'ятся относительно лобби — пороги калибруются на матч.
- **Closet configs:** second-moment EMA даёт coefficient of variation; скриптовое поведение остаётся подозрительно одинаковым даже ниже абсолютных порогов.
- **Вывод:** variance важнее абсолютных значений. Идеально повторяемый паттерн — сам по себе признак.

### 1.5. Ban-репорты и тайминги ввода

Источник: [Banned? Post info!](https://www.unknowncheats.me/forum/counter-strike-2-a/719377-banned-post-info.html) (страницы 1–2, 2025–2026)

- **Triggerbot без задержки** — 20 часов / 30 дней VAC live; несколько mouse down/up в одном 1 ms интервале — бан. Фикс: гарантированная задержка между input-событиями.
- **Aimbot** — часто бан в течение ~1 игры; triggerbot без аима мог жить дольше (данные противоречивые).
- **RCS с Arduino Leonardo + syscalls, только чтение** — баны после 4–5 матчей; причина, по мнению треда, не запись памяти, а фиксированные тайминги/консистентность input.
- **ESP-only:** blatant/prefire/wallbang → бан; пассивный ESP без агрессии — реже.
- **Humanization, которая повторялась в треде:**
  - не жать aim каждую перестрелку — 2–3 килла без аима, потом 1–2 с аимом;
  - не pre-clamp'ить угол заранее; реагировать после действия противника;
  - ограничить wallbang/prefire;
  - избегать фиксированных таймингов RCS и одинаковых паттернов;
  - следить за задержкой между mouse down/up.
- **Trust factor (анекдоты):** prime/trusted аккаунты живут дольше; fresh/non-prime — VAC live чаще; semi-rage снижает trust; трата денег на Steam (~$100) по одному отчёту подняла trust. Это не техническая защита.

### 1.6. Чтение памяти, handle и classic VAC

- [External read detection](https://www.unknowncheats.me/forum/counter-strike-2-a/784098-external-read-detection.html) (ноябрь 2026): по наблюдению форума, текущие VAC usermode-модули не активны; `OpenProcess(PROCESS_VM_READ)` + `ReadProcessMemory` сейчас считаются нормальными. VAC live/VACnet — playstyle-based; classic VAC — отдельно. **Это форумное наблюдение, не официальное заявление Valve; после обновления может измениться.**
- [VAC live](https://www.unknowncheats.me/forum/counter-strike-2-a/785830-vac-live.html) (декабрь 2026): wallhack и perfect bhop в треде считают безопасными; silent aim и «экстремальный» triggerbot приводят к VAC live. «Безопасно» здесь = «в репортах не банили», а не гарантия.
- [Detection VAC](https://www.unknowncheats.me/forum/counter-strike-2-a/782016-detection-vac.html) (2026): мнение из треда — VAC live работает server-side, поэтому ring3/ring0/ring-1 чтения и запись chams-материалов — не то, что VAC live проверяет. Classic VAC при этом остаётся отдельной usermode-проверкой.
- [CS2 external VAC bypass architecture alternatives](https://www.unknowncheats.me/forum/anti-cheat-research/765653-cs2-external-vac-bypass-architecture-alternatives.html) (август 2026): OP спрашивает про отпечатки handle/overlay и просит альтернативы; ответов в треде нет. Публичного рецепта «как спрятать external от VAC» там не появилось.
- [External read/write method probably detected](https://www.unknowncheats.me/forum/anti-cheat-research/767692-external-read-write-method-probably-detected.html) (август 2026): общий anti-cheat research, не CS2-специфика — AC может ходить по page table, поднимать mapped game pages, использовать NMI/interrupts и находить скрытые page table. Полезно как напоминание, что «скрытая» память не обязательно скрыта.
- **Анекдоты из тредов:** даже read-only WH/ESP иногда получает VAC live (20 часов), особенно на новых аккаунтах; на аккаунтах с инвентарём/высоким trust — мягче; 2 kills through smoke на новом аккаунте могут поднять score. Не гарантия.

**Итог по детекту:** на декабрь 2026 публичного подтверждения, что чистый read-only external детектится classic VAC, нет. Но VAC live — поведенческий, и он банит read-only ESP/WH по паттернам игры. «Read-only» — это про поверхность classic VAC, а не про иммунитет.

---

## 2. Запись памяти (write-based external)

### 2.1. Что известно

- [Memory writing](https://www.unknowncheats.me/forum/counter-strike-2-a/783695-memory-writing.html) (25.11.2026): OP спрашивает, проверяются ли только записи вне game-space и отличается ли kernel `WriteProcessMemory` от usermode `WriteProcessMemory`. **Ответов нет.** Публичного разбора «какие именно записи VAC видит» на форуме нет.
- [WriteMemory Cs2](https://www.unknowncheats.me/forum/counter-strike-2-a/735992-writememory-cs2.html) (29.01.2026): в треде писали, что WPM может приводить к red trust. Подтверждения нет; это мнение.
- [External read detection](https://www.unknowncheats.me/forum/counter-strike-2-a/784098-external-read-detection.html) (ноябрь 2026): чистый RPM сейчас не считается проблемой, а VAC live — поведенческий. Это **не** доказывает, что WPM безопасен: про запись там речи нет.
- [External skinchanger crashes](https://www.unknowncheats.me/forum/counter-strike-2-a/775407-external-skinchanger-crashes-applying-skin-after-update.html) (октябрь 2026): usermode RPM/WPM skinchanger пишет `m_iItemIDHigh`, `m_nFallbackPaintKit`, аллоцирует attribute list и вызывает `RegenerateWeaponSkins`. После обновления крашится на записи по `RegenerateWeaponSkins + 0x52`. Это проблема стабильности, а не детекта, но показывает цену записи.
- **FemboyChanger** ([тред](https://www.unknowncheats.me/forum/counter-strike-2-a/741720-femboychanger-net-external-skin-changer.html), активен в ноябре 2026) пишет в модуль игры по `_regenerateWeaponSkinsAddr + 0x52` и использует `CreateRemoteThread`. Это уже не «read-only external», а полноценный write-based подход.

### 2.2. Чего никто публично не подтвердил

- Что usermode WPM детектится так же, как kernel WPM.
- Что VAC проверяет только записи вне game-space.
- Что WPM сам по себе (без поведенческих признаков) приводит к VAC live.
- Что kernel-драйвер с WPM безопаснее usermode WPM для CS2.

**Отсутствие репортов ≠ безопасность.** По форуму видно только отсутствие публичных доказательств детекта, а не доказательство невидимости.

### 2.3. Практические риски write-based external

- **Краши на обновлениях:** вызов внутренней функции игры (`RegenerateWeaponSkins`) требует правильного состояния; сигнатура и смещение `+0x52` меняются.
- **`CreateRemoteThread`** — сильный признак для любого AC; FemboyChanger использует его открыто.
- **Supply chain:** FemboyChanger тянет offsets/скины с удалённого сервера; это риск подмены.
- **Usercmd rewrite** для обхода VACnet — тоже WPM, только в command ring. Это самый эффективный способ снизить score, но он полностью ломает read-only модель.
- **Вывод:** для проекта `cs2overlay` запись памяти остаётся вне runtime. Раздел нужен, чтобы понимать, как устроены write-based skinchanger'ы и почему они хрупкие.

---

## 3. External skinchanger'ы

### 3.1. Два подхода

1. **Read-only рендер модели.** Overlay сам рисует viewmodel/оружие/перчатки/нож по костям игры. В память игры не пишет, econ-предметы не меняет. Меняет только то, что видит ваш клиент; другие игроки ваши скины обычно не видят. Ограничения: освещение, шейдеры, анимации, привязка к рукам.
2. **Write-based.** Меняются атрибуты econ-предмета (`m_iItemIDHigh`, `m_nFallbackPaintKit`, subclass, bodygroups) и вызывается игровая функция (`RegenerateWeaponSkins`, `UpdateSubClass`, `SetBodyGroup`). Работают ножи/перчатки/агенты, но это запись в память и вызовы функций игры; хрупко к обновлениям.

### 3.2. Сводная таблица

| Тред | Дата | Подход | Состояние |
|---|---|---|---|
| [ASSR — perfect ext. skinchange (knife)](https://www.unknowncheats.me/forum/counter-strike-2-a/785728-assr-perfect-ext-skinchange-knife.html) | 05.12.2026 | read-only рендер | Шоукейс, исходников нет |
| [ARSS — CS Ext Skinchange Zero RPM](https://www.unknowncheats.me/forum/counter-strike-2-a/780670-cs-ext-skinchange-zero-rpm.html) | 11.11.2026 | read-only рендер + DX11 overlay | Шоукейс, исходников нет |
| [External CS2 skin/knife/glove/agent changer](https://www.unknowncheats.me/forum/counter-strike-2-a/780541-external-cs2-skin-knife-glove-agent-changer.html) | 09.11.2026 | write-based, прогресс-лог | Релиза нет |
| [External knife/glove changer — model, subclass, animations](https://www.unknowncheats.me/forum/counter-strike-2-a/782034-external-knife-glove-changer-model-subclass-animations.html) | 17.11.2026 | write-based, C# | Разбор механики, не релиз |
| [FemboyChanger — .NET external skin changer](https://www.unknowncheats.me/forum/counter-strike-2-a/741720-femboychanger-net-external-skin-changer.html) | активен 11.2026 | write-based, .NET | Есть source |
| [CS2 External Skin Changer + Source](https://www.unknowncheats.me/forum/counter-strike-releases/738534-cs2-external-skin-changer-source.html) | 14.02.2026 | write-based, paintkit-only | Последняя активность 06.2026; ножи/перчатки не работают |
| [External skinchanger crashes after update](https://www.unknowncheats.me/forum/counter-strike-2-a/775407-external-skinchanger-crashes-applying-skin-after-update.html) | 10.2026 | write-based, usermode RPM/WPM | Разбор краша |
| [External viewmodel](https://www.unknowncheats.me/forum/counter-strike-2-a/780954-external-viewmodel.html) | 11.11.2026 | read-only bone source | Полезно для рендера viewmodel |

### 3.3. Read-only рендер: ASSR и ARSS

- **ASSR** ([785728](https://www.unknowncheats.me/forum/counter-strike-2-a/785728-assr-perfect-ext-skinchange-knife.html), 05.12.2026): внешний read-only показ. Заявлены lighting-aware paintkits, анимации ножа, sticker shaders. Исходников нет. В треде отмечено: внешний рендер модели выглядит хуже, чем применение paintkit к уже имеющейся модели. Причина — внешняя модель не является реальным оружием игрока: страдают освещение, шейдеры и привязка.
- **ARSS / CS Ext Skinchange Zero RPM** ([780670](https://www.unknowncheats.me/forum/counter-strike-2-a/780670-cs-ext-skinchange-zero-rpm.html), 11.11.2026): внешний DX11 overlay, 3D viewmodel skinchanger, замена перчаток/ножа с сохранением скелетной иерархии, 3D-превью предмета, 2D radar. Исходников нет. Это самый сильный read-only шоукейс из найденных.
- **External viewmodel** ([780954](https://www.unknowncheats.me/forum/counter-strike-2-a/780954-external-viewmodel.html), 11.11.2026): source для внешних костей оружия/рук. Полезен, если делать read-only viewmodel-рендер.
- **Вывод:** read-only скинченджер возможен, но качество ниже write-based/internal. Если нужен «идеальный» вид — либо писать в econ-предметы, либо мириться с внешним рендером.

### 3.4. Write-based: FemboyChanger, 780541, 775407, 782034

- **FemboyChanger** ([741720](https://www.unknowncheats.me/forum/counter-strike-2-a/741720-femboychanger-net-external-skin-changer.html), активен в ноябре 2026): .NET external skinchanger, есть source. По заявлению в треде, перчатки и анимации работают с external-подходом. Пишет в модуль игры по `_regenerateWeaponSkinsAddr + 0x52`, использует `CreateRemoteThread`, тянет offsets/скины с удалённого сервера. **Это не read-only; для проекта — только справочно.**
- **External CS2 skin/knife/glove/agent changer** ([780541](https://www.unknowncheats.me/forum/counter-strike-2-a/780541-external-cs2-skin-knife-glove-agent-changer.html), 09.11.2026): прогресс-лог на базе FemboyChanger; скины, ножи, перчатки, агенты. Релиза нет.
- **775407** ([октябрь 2026](https://www.unknowncheats.me/forum/counter-strike-2-a/775407-external-skinchanger-crashes-applying-skin-after-update.html)): usermode RPM/WPM скинченджер. Пишет `m_iItemIDHigh`, `m_nFallbackPaintKit`, аллоцирует attribute list, вызывает `RegenerateWeaponSkins`. После обновления крашится на записи по `RegenerateWeaponSkins + 0x52`. Сигнатура функции в треде:
  `48 83 EC ? E8 ? ? ? ? 48 85 C0 0F 84 ? ? ? ? 48 8B 10`
- **738534** ([14.02.2026](https://www.unknowncheats.me/forum/counter-strike-releases/738534-cs2-external-skin-changer-source.html)): внешний paintkit-only скинченджер с source. Ножи/перчатки не работают; последняя активность — июнь 2026. Полезен как минимальный пример работы с paintkit, но не как актуальный чит.
- **782034** ([17.11.2026](https://www.unknowncheats.me/forum/counter-strike-2-a/782034-external-knife-glove-changer-model-subclass-animations.html)): внешний C# разбор механики ножа/перчаток. Не релиз, а набор констант и порядка вызовов — см. ниже.

### 3.5. Ключевые константы и механика (782034, ноябрь 2026)

- `m_nSubclassID` — смещение `0x380`.
- Вызов `UpdateSubClass` — с throttle **250 ms**, чтобы игра успевала применить subclass.
- **Порядок свопа модели критичен.** В треде разбирается ситуация, когда нож не оказывается в руке; порядок model/subclass и анимаций критичен.
- **Перчатки вешаются на entity рук (arms),** а не на оружие.
- `SetBodyGroup` — по имени, с cooldown **1000 ms**.
- Fallback — `modelState + 0x258`, если основной путь не сработал.
- Используется **legacy mesh mask**.
- `CUtlStringToken` = **MurmurHash2** с seed `0x31415926`.
- Для анимаций ножа всё равно понадобился **manual-mapped agent** (внутренний компонент). Чистый external не покрывает хуки анимаций — это важное ограничение.
- **Все смещения — под билд ноября 2026.** После обновления игры их нужно проверять заново.

### 3.6. Краши и хрупкость

- **`RegenerateWeaponSkins + 0x52`** — общее больное место: и FemboyChanger, и 775407 указывают на этот адрес. Если писать атрибуты в неправильном порядке или вызывать функцию в неправильном состоянии, игра крашится.
- **Обновления игры** ломают и сигнатуру, и смещение; 738534 прямо предупреждает, что после обновления релиз может не работать до апдейта.
- **Ножи/перчатки внешне** — самая хрупкая часть: 738534 их вообще не осилил; 782034 потребовал manual-mapped agent для анимаций.
- **`-insecure`** — обходной путь, который ломает игру для trusted-серверов; см. ниже.

### 3.7. Trusted servers и `-insecure`

Источник: [I need help with making my skinchanger work in trusted servers](https://www.unknowncheats.me/forum/counter-strike-2-a/781568-help-skinchanger-trusted-servers.html) (15–18.11.2026)

- Автор собрал скинченджер, который работает только при запуске игры с `-insecure`. В обычном режиме игра пишет: «Some of your game files have been detected to have no signatures or invalid signatures. You will not be allowed to join any VAC secure servers.»
- Совет в треде: брать рабочий source и **manual-map DLL**, то есть уходить во внутренний путь. Для чистого external это не решение.
- **Вывод:** write-based external скинченджер в CS2 — это не «просто WPM»; он часто требует изменения файлов/загрузки компонента и всё равно упирается в подписи и trusted-режим.

### 3.8. Вывод для проекта

- В read-only модели `cs2overlay` допустим только **внешний рендер viewmodel/модели** (ASSR/ARSS-подход): читаем кости, рисуем GLB, ничего не пишем.
- **Не вызывать** `RegenerateWeaponSkins`, `UpdateSubClass`, `SetBodyGroup` и не писать econ-атрибуты: это ломает read-only правило и хрупко к обновлениям.
- Ожидать, что внешний рендер будет хуже по освещению/шейдерам/анимациям, чем write-based/internal. Это не баг, а потолок подхода.

---

## 4. External chams

### 4.1. Архитектура

- **Axum External Chams** ([754536](https://www.unknowncheats.me/forum/counter-strike-2-a/754536-axum-external-chams.html), май 2026; оффсеты под build 14164, 22.05.2026; последний пост — июль 2026): полностью внешний overlay. Читает память, рисует GLB-меши игроков, есть GPU/CPU render, visible/hidden цвета, wireframe. Требует обновления оффсетов; на декабрь 2026 это уже не актуальный билд.
- [Draw chams externally](https://www.unknowncheats.me/forum/counter-strike-2-a/744681-draw-chams-externally.html) (март 2026): полный GLB skinned-mesh рендерер. Читает кости игры, загружает меш, рисует до ImGui. В треде отмечены проблемы: W2S, растяжение костей, глубина.
- [External chams GPU](https://www.unknowncheats.me/forum/counter-strike-2-a/739670-external-chams-gpu.html) (февраль 2026): GLB через Source2Viewer, `fastgltf`, парсер `vmdl_c`, depth prepass. Полезно как референс пайплайна.
- [External preview models / ESP preview](https://www.unknowncheats.me/forum/counter-strike-2-a/745621-external-preview-models-esp-preview.html) (март 2026): GLB-превью игрока в панели, отдельный ortho render pass.

**Общая схема:**
1. Прочитать кости игрока и их трансформы.
2. Построить skinning-матрицы.
3. Загрузить GLB-меш (Source2Viewer → GLB → fastgltf).
4. Нарисовать меш в overlay с depth prepass/сортировкой.
5. Для visible/hidden — два прохода: обычный и «сквозь стену» с другим цветом; видимость брать из trace/spotted.

### 4.2. Кости, dormancy и IBM

- [CS2 external chams bones dormancy](https://www.unknowncheats.me/forum/counter-strike-2-a/748372-cs2-external-chams-bones-dormancy.html) (апрель 2026): bone array — `0x1E0`, count — `0x1F0`. Игра перестаёт обновлять кости дальше ~27-й; из-за этого дальние/невидимые игроки «застывают» и меш растягивается.
- [Chams distortion fix](https://www.unknowncheats.me/forum/counter-strike-2-a/746152-chams-distortion-fix.html) (апрель 2026): реконструкция через **IBM** (inverse bind matrices) и родителей костей для дальних/dormant костей. Это исправляет растяжение, когда live-трансформ кости устарел.
- **Практика:** если кость dormant, нельзя просто брать её текущую матрицу; нужно восстанавливать позу через bind pose + родительскую цепочку + IBM. Иначе на дистанции меш «взрывается».
- **Оффсеты `0x1E0`/`0x1F0` — под билд апреля 2026.** Проверять перед использованием.

### 4.3. Стили и материалы

- **Vesta External** ([764247](https://www.unknowncheats.me/forum/counter-strike-2-a/764247-vesta-external.html), 1.2.5 approved 04.12.2026, активен 08.12.2026): GPU chams с visible/invisible материалами и стилями **solid / shaded / glow / outline / iridescent / glossy / water-flow / wireframe**. Это хороший список направлений для материалов.
- **Axum:** visible/hidden цвета + wireframe.
- **Глубина:** у внешнего overlay нет доступа к depth buffer игры; глубина решается собственным depth prepass по GLB или сортировкой. Именно поэтому в 739670 и 744681 обсуждают depth prepass, а не «просто рисуем поверх».

### 4.4. Preview и hitbox overlay

- **Preview models** ([745621](https://www.unknowncheats.me/forum/counter-strike-2-a/745621-external-preview-models-esp-preview.html)): 3D-превью игрока в меню/панели; отдельный ortho-проход, чтобы модель не зависела от игровой камеры.
- **Hitbox overlay** ([732412](https://www.unknowncheats.me/forum/counter-strike-2-a/732412-external-hitbox-overlay-aka-chams.html), январь 2026): капсулы хитбоксов, **не настоящие chams**. Дешевле и стабильнее, но это не меш и не скиннинг.

### 4.5. Что это значит для `cs2overlay`

- В `Structure.md` текущий Chams использует **bind-pose orientation из GLB + live translation из игры**, а не полный Source 2 bone rotation pipeline. Это причина, почему деформация может выглядеть неправильно.
- Следующий шаг по форумным референсам — **IBM-реконструкция** (746152/748372): родительские кости + inverse bind matrices + обработка dormant-костей.
- Если данные костей невалидны — **пропускать draw**, а не пушить мусорные матрицы в GPU (правило из `Structure.md`).
- Chams — чисто визуальная фича, запись в память не нужна.

---

## 5. External visuals / overlay

### 5.1. Крупные external-релизы

| Релиз | Дата/статус | Что взять |
|---|---|---|
| [Vesta External](https://www.unknowncheats.me/forum/counter-strike-2-a/764247-vesta-external.html) | 1.2.5 — 04.12.2026; активен 08.12.2026 | user-mode external, read-only handle; GPU chams со стилями; world ESP, radar, sound ESP, spectator list, grenade prediction, bullet tracers, OBS exclusion, Lua; скинченджера нет |
| [Essentials External](https://www.unknowncheats.me/forum/counter-strike-2-a/743326-essentials-external.html) | март 2026; последний пост 26.03.2026 | chams, kill effect, bullet tracers, world particles; бинарник устарел, полезен как список фич |
| [cs2-external-catalyst](https://www.unknowncheats.me/forum/counter-strike-2-a/744009-cs2-external-catalyst.html) | март 2026; «dead project» 22.10.2026; последний пост 06.12.2026 | external visuals/aimbot, GLB-меши, fullscreen; на декабрь 2026 не актуален |
| [AI CS2 external](https://www.unknowncheats.me/forum/counter-strike-2-a/777199-ai-cs2-external-opencode-agentrouters-deepseek-v4-1-flash-free-deepseek.html) | октябрь 2026 | read-only external, DirectComposition overlay, полный source; хороший архитектурный референс |
| [CS2 Python External — MS Mesh](https://www.unknowncheats.me/forum/counter-strike-releases/779542-cs2-python-external-ms-mesh-release-source.html) | 02.11.2026; 18 постов, последний 18.11.2026 | open-source Python external; полезен для overlay-инженерии |
| [cs2ext](https://www.unknowncheats.me/forum/counter-strike-2-releases/743542-cs2ext-external-read-kernel-esp-radar-source.html) | v1.11, апрель 2026 | три backend'а памяти, ESP/radar, авто-оффсеты; архитектурный референс |

По Vesta в треде 06.12.2026 был один отчёт «i got vac»; подтверждений и разбора нет — единичный случай, не статистика.

### 5.2. Overlay-инженерия

- **Python external (MS Mesh)** ([779542](https://www.unknowncheats.me/forum/counter-strike-releases/779542-cs2-python-external-ms-mesh-release-source.html), 02.11.2026): при перемещении/пересоздании overlay старый Win32 clipping region может «залипнуть» и залить игру чёрным. При движении/ресайзе overlay clipping region нужно пересоздавать. Это прямо релевантно нашему `Overlay::UpdatePosition`.
- **AI external** ([777199](https://www.unknowncheats.me/forum/counter-strike-2-a/777199-ai-cs2-external-opencode-agentrouters-deepseek-v4-1-flash-free-deepseek.html), октябрь 2026): DirectComposition вместо классического layered window; полный source. Полезно сравнить с нашим DX11 layered overlay.
- **cs2ext** ([743542](https://www.unknowncheats.me/forum/counter-strike-2-releases/743542-cs2ext-external-read-kernel-esp-radar-source.html), v1.11, апрель 2026):
  - **WinApi** — `OpenProcess`/`ReadProcessMemory` (может детектиться);
  - **Syscall** — indirect syscalls (всё ещё виден open handle к cs2);
  - **Kernel** — ioctl-драйвер, handle к cs2 нет (автор рекомендует).
  - Фичи: ESP (box/name/hp/weapon/skeleton/chams/distance fade), radar, spectator list, crosshair, grenade helper (lineups из csnades), aimbot/triggerbot с vis check, Discord overlay hijack (fallback `CreateWindow`), `.ini`-конфиг, авто-обновление offsets через a2x cs2-dumper.
  - **kdmapper:** поддержка в v1.11; kernel-режим требует admin; антивирус/ядро-античит может блокировать загрузку драйвера (`StartService failed 1450/5`); драйвер висит до перезагрузки; не UD для kernel AC, только для VAC.
  - **Ограничения:** syscall-backend читал процесс, но не ентити; v1.11 давал FPS loss/freeze в игре (в spectator — нет); на август–сентябрь 2026 авто-dumper не работал и «only aimbot works». Исходник полезен как архитектура, но не как готовый текущий чит.

### 5.3. Read-only визуальные трюки

- **NoFlash** ([773469](https://www.unknowncheats.me/forum/counter-strike-2-a/773469-external-noflash.html), сентябрь 2026): overlay-composite NoFlash. Использовать `m_flFlashOverlayAlpha`; на том билде offset — `0x1504`. Читаем alpha и рисуем чёрный/прозрачный слой.
- **External hitmarker** ([754846](https://www.unknowncheats.me/forum/counter-strike-2-a/754846-external-hitmarker.html), активен в ноябре 2026): read-only через `m_pBulletServices` + `m_totalHitsOnServer`. Хорошо ложится на нашу combat telemetry.
- **Sniper crosshair** ([739541](https://www.unknowncheats.me/forum/counter-strike-2-a/739541-read-sniper-crosshair.html), 2026): рисовать из convars — `cl_crosshairstyle`, `cl_crosshairgap`, `cl_crosshairsize`, `cl_crosshairthickness`, `cl_crosshaircolor_*`, `cl_crosshairalpha`; учитывать `m_bIsScoped`; масштаб `screen_h / 480`; стили 0–9.
- **CVar Changer** ([754261](https://www.unknowncheats.me/forum/counter-strike-releases/754261-cs2-cvar-changer-external-fullbright-recoil-control-fov-world-chams.html), 25.05.2026; последний пост 05.11.2026): fullbright, world chams (AO proxy), FOV override, no recoil cam; chams иногда мерцает; no-recoil-cam может быть виден в spectate (открытый вопрос). Требует записи CVar'ов, поэтому не вписывается в наш read-only режим. «World chams» здесь — AO proxy, а не GLB-меши.
- **Skybox/lighting** ([785283](https://www.unknowncheats.me/forum/counter-strike-2-a/785283-change-skybox-lighting-settings-external-mode-th.html), 02.12.2026): внешний чит может только наложить/извлечь skybox с depth testing; напрямую менять skybox/lighting настройки нельзя. Для world modulation нужен internal/CVar-путь.

### 5.4. Пределы external

- [CS2 external capabilitys](https://www.unknowncheats.me/forum/counter-strike-2-a/782422-cs2-external-capabilitys.html) (2026): «Essentially you can do anything, just worse» — external может рендерить модели с корректной глубиной и накладывать legacy-скины на HD-модели, но качество и контроль ниже internal.
- **Чего external не даёт без записи:** менять CVar'ы (fullbright/FOV/no recoil cam), напрямую управлять skybox/lighting, менять econ-предметы, вызывать игровые функции.
- **Чего external не даёт даже с рендером:** идеального совпадения освещения/шейдеров с игрой; внешняя модель — не реальный предмет.
- **Скинченджер:** read-only рендер — только локальная картинка; write-based — реальные econ-изменения, но запись и хрупкость.

---

## 6. Aim / trigger / RCS / input

### 6.1. Настройки, которые повторяют на форуме

- Smoothing ≥6–7 (11 — комфортно), FOV ≤5° (лучше dynamic), trigger delay ≥150–250 ms, target-switch delay, ограниченные wallbang/prefire.
- Не жать aim каждую перестрелку: 2–3 килла без аима, потом 1–2 с аимом.
- Не pre-clamp'ить угол заранее; реагировать после действия противника.
- Избегать фиксированных таймингов RCS и одинаковых паттернов.
- Следить за задержкой между mouse down/up; несколько событий в 1 ms — почти гарантированный VAC live.

### 6.2. Input backend

- [Aimbot mouse input — VAC live](https://www.unknowncheats.me/forum/counter-strike-2-a/782001-aimbot-mouse-input-vaclive.html) (17.11.2026): в треде только OP, спрашивает, лучше ли заменить `mouse_event` на `NtUserInjectMouseInput → SendInput → mouse_event fallback`. **Ответа/подтверждения нет** — не считать доказанным.
- **Практика:** не отправлять несколько mouse down/up в одном 1 ms интервале; выдерживать задержку. Даже «человеческий» input с фиксированными таймингами ловится поведенчески (см. RCS-репорт в 1.5).
- **Hardware mouse** (Arduino и т.п.) — внешний путь без записи в память, но фиксированные тайминги всё равно дают бан по поведению.

### 6.3. Force shot / air shooting

Источник: [Force Shot & Air-shooting understanding](https://www.unknowncheats.me/forum/counter-strike-2-a/781761-force-shot-air-shooting.html) (16–24.11.2026)

- Не полагаться на точное `WeaponLowestInaccuracy` при высокой скорости: на bhop/strafing inaccuracy может не достигать минимума.
- Проверять **predicted inaccuracy vs real value** на тике выстрела; учитывать accuracy penalty, а не только симуляцию движения.
- **Одного тика counter-strafe достаточно только на низкой скорости.** На высокой — тормозить заранее, иначе apex-shot не получается.
- Не добавлять случайные tolerance'ы, чтобы «пролезть» hitchance: это даёт false positives.
- Ориентироваться на текущий spread + hitchance, а не на абсолютный минимум inaccuracy.

### 6.4. RCS

- Читать `m_aimPunchCache`; `newAngles = current - (aimPunch - oldPunch) * 2`; нормализовать углы.
- Windmouse; случайные smoothness (2–6) и delay (40–60 ms); не повторять один и тот же паттерн.
- **Осторожно:** это старые проектные заметки; оффсеты и формула требуют проверки на текущем билде. Фиксированные тайминги RCS — отдельный поведенческий признак.

### 6.5. Usercmd rewrite

- Главный оставшийся способ снизить VACnet-score: найти command ring, каждый тик читать текущие углы, ограничивать шаг ~4–6°, добавлять layered noise, писать обратно.
- **Требует WPM** и полностью ломает read-only модель. Если проект когда-нибудь отойдёт от read-only — это отдельное решение с отдельными рисками.
- Variance не должна схлопываться: идеально повторяемый паттерн — признак скрипта.

---

## 7. Оффсеты, паттерны, ресурсы

- [Counter-Strike 2 Reversal, Structs and Offsets](https://www.unknowncheats.me/forum/counter-strike-2-a/576077-counter-strike-2-reversal-structs-offsets.html) — sticky-тред с offsets/patterns/structs; 596 страниц, страница 1 — 2023 год, актуальное искать на последних страницах.
- [cspatterns.dev](https://cspatterns.dev) — patterns для CS2.
- **cs2-dumper / a2x** — авто-обновление offsets; cs2ext использовал его, но в августе–сентябре 2026 пользователи сообщали о поломке авто-дампа.
- **Source2Viewer + fastgltf + `vmdl_c` parser** — пайплайн для external chams (739670): экспорт GLB, загрузка, depth prepass.
- [External viewmodel](https://www.unknowncheats.me/forum/counter-strike-2-a/780954-external-viewmodel.html) (11.11.2026) — source для внешних костей оружия/рук.
- CS2 — x64, рендер DX11/Vulkan; для нашего overlay важен DX11.
- **Билды из тредов:** 26598758 (11.11.2026, 1.41.9.7), 26738309 (17.11.2026, 1.41.9.8) — без AC/networking изменений; Axum-оффсеты — build 14164 (22.05.2026). Это исторические снимки, не «текущие оффсеты».
- **Правило:** любые смещения из этого файла — только ориентир. Перед использованием сверять с текущим дампом и последними страницами offsets-треда.

---

## 8. Что удалено и почему

При переписывании под external-only убрано:

- **DMA:** SmmMem, meownya2dma, DMA-треды, two-PC/hardware aim (MAKCU/KMBOX), web radar. Это другая архитектура, к отдельному процессу на одной машине не относится.
- **Faceit:** любые упоминания и обсуждения. Внешний чит для VAC-матчей и Faceit — разные задачи; Faceit в проект не входит.
- **Internal:** superduperhaze, internal chams/KV3 (`GeneratePrimitives`, `CKeyValues3`, `CreateMaterialFromResource`), internal CVar-changer, internal aim/trigger. Это не external; код не копируется.
- **Insecure Boot / SMM** — research-ветки про обход Secure Boot и доступ к памяти через SMM; к read-only overlay не относятся.
- **Устаревшее:** треды 2023–2025 без активности в 2026, старый CSGO source, TrollWare, menu/ESP showcase, Linux post-process, aspect ratio, EAC/Vanguard-специфика, world modulation/frost/wind/snow/texture bug (internal-хуки scenesystem).
- **Дубликаты и очередь чтения:** повторяющиеся разделы и статусы «прочитано/в очереди» заменены ссылками и датами по месту.

**Почему:** файл должен помогать текущему проекту — read-only external overlay. Внутренние, DMA и Faceit-материалы создают ложное впечатление применимости и мешают искать актуальные external-референсы.

---

## 9. Быстрый чеклист для `cs2overlay`

- **Runtime:** только RPM/NtReadVirtualMemory; никакого WPM, `CreateRemoteThread`, вызовов функций игры.
- **Chams:** GLB + кости + IBM-реконструкция + depth prepass; обрабатывать dormant-кости; visible/hidden — два прохода; при невалидных данных — skip draw.
- **ESP:** telemetry-driven; hitmarker — `m_pBulletServices` + `m_totalHitsOnServer`; tracers — из событий, не из ad-hoc эвристик.
- **Aimbot/trigger:** humanization, smoothing ≥6–7, FOV ≤5°, trigger delay ≥150–250 ms; не спамить mouse down/up; не писать usercmd.
- **Visuals:** NoFlash — чтение `m_flFlashOverlayAlpha`; crosshair — convars + `m_bIsScoped`; skybox — только overlay с depth testing, без прямого изменения.
- **Skinchanger:** только read-only рендер viewmodel (ASSR/ARSS-подход). Write-based (FemboyChanger/782034/775407) — справочно, не для runtime.
- **Detection:** VAC live — поведенческий; classic VAC — отдельно. Не считать read-only гарантией; избегать snap'ов, glued tracking, instant trigger и фиксированных таймингов.
- **Offsets:** всегда перепроверять дамп; смещения из тредов — только ориентир под конкретный билд.
