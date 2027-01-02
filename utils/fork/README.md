# Локальная сборка fork и подготовка genesis

Рабочая ветка разработки. **Не запускать как mainnet.** Ветка поддерживает только изолированную сборку FORK_DEVNET. Для нового независимого экспериментального genesis используйте только режим `FORK_DEVNET=1`.

## Сборка без GitHub Actions

Подготовить отдельный Linux x86_64 стенд с установленными компилятором C++17, CMake, Git, Boost >= 1.83 и OpenSSL со статическими библиотеками. Порядок подготовки зависимостей — в [README upstream](../../README.md#dependencies) и [конфигурации штатных тестов](../../.github/workflows/tests-linux.yml); для соответствия проверяемому baseline ориентироваться на Boost 1.84.0 и OpenSSL 3.5.8. Скрипт не скачивает и не устанавливает пакеты, не меняет системные настройки и не запускает ноды. На малом сервере выделить отдельный build host.

Из корня клона:

```bash
git submodule update --init --recursive -- contrib/jwt-cpp
export BOOST_ROOT=/path/to/boost
export OPENSSL_ROOT_DIR=/path/to/openssl
# Сборка подготовки genesis без отчёта:
FORK_DEVNET=1 BUILD_JOBS=2 bash utils/fork/build-local.sh prepare

# После генерации собственного отчёта genesis:
export FORK_DEVNET_GENESIS_REPORT=/path/to/local.fork-genesis.txt
FORK_DEVNET=1 BUILD_JOBS=2 bash utils/fork/build-local.sh all
```

Команда `all` собирает daemon, simplewallet, connectivity_tool и нативные тесты, `test` только нативные тесты. BUILD_DIR по умолчанию build/fork-devnet-native. Логи конфигурации, сборки и тестов, SHA исходников и submodules, версии toolchain остаются в BUILD_DIR. Скрипт не запускает daemon. Исторический BUILD_TESTS не поддерживается: используйте BUILD_NATIVE_TESTS. Исторический генератор не входит в нативную сборку; сценарии доступны в Git до его удаления, а оставшиеся проверочные цели описаны в NATIVE_INTEGRATION_GATE.md. Для связанных тестов используются те же библиотеки и конфигурация протокола, что у daemon; assert не отключён даже в Release.


## Проверка строгого парсера без зависимостей ядра

```bash
g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror \
  -fsanitize=undefined utils/fork/tests/genesis_manifest_test.cpp \
  -o /tmp/fork-genesis-manifest-test
/tmp/fork-genesis-manifest-test
```

Тесты покрывают точный разбор uint64, суммы больше 2^53, сценарий 10 млн при 12 знаках, верхнюю границу uint64, переполнение, ошибки синтаксиса, повторяющиеся адреса, лимит выходов, пустой manifest, CRLF и несовпадающий итог. Адреса в unit-тестах — синтетические строки; это **не** проверенные кошельки.

## Экспериментальная генерация кандидата

`cryptoplatform-tool --generate-fork-genesis` создаёт нативный genesis. Формат экспериментального manifest — UTF-8/ASCII TSV, одна строка на один выход, строго:

```text
<amount_atomic>\t<canonical_standard_address>
```

В реальном файле разделитель — символ табуляции, без заголовков, комментариев, пробелов, пустых строк и повторяющихся адресов. Суммы — положительные десятичные целые в atomic units. Сумма всех строк должна совпадать с отдельно переданным ожидаемым итогом. Использовать исключительно **тестовые** публичные адреса текущего скомпилированного формата. Пока поддерживается только обычный canonical address; другие виды адресов требуют отдельных тестов. Один адрес = один выход для существующего genesis dictionary. Не использовать seed-фразы и секреты резервов.

Для сценария 10 млн монет при **текущих** 12 знаках итог в atomic units равен 10000000000000000000. Это проверочная гипотеза, не окончательный выбор делимости и не утверждение production-эмиссии.

```bash
build/fork-local/src/cryptoplatform-tool \
  --generate-fork-genesis /path/to/TEST-ONLY-allocations.tsv \
  --fork-genesis-total 10000000000000000000
```

Результат — отдельный файл с суффиксом .fork-genesis.txt. Утилита проверяет формат и итог, canonical адреса, коллизии словаря, успешную сборку и десериализацию coinbase, каждый выход, ключ получателя и точную сумму. В отчёте — blob в hex, tx hash, tx public key, dictionary offsets, сумма и признак соответствия текущему PREMINE_AMOUNT. Одноразовый приватный ключ транзакции не выгружается. Существующий output файл не перезаписывается. При ошибке не использовать старые/частичные файлы.

В baseline (`FORK_DEVNET=0`) исходный PREMINE_AMOUNT несовместим с новым целевым итогом. Даже успешное создание кандидата не делает его действительным в текущем консенсусе. Утилита не изменяет встроенный genesis, не создаёт ноду или кошелёк, не публикует транзакции, не подключается к P2P сети. Применение blob возможно отдельно после испытаний и review, вместе с network isolation и согласованной спецификацией.

## Статус проверки

- Bash syntax / локальный отказ при отсутствии cmake — проверены.
- Самостоятельный C++17 тест manifest — пройден в GCC 14.2, UB sanitizer; ASan пройден с detect_leaks=0 (LeakSanitizer недоступен в текущей песочнице).
- Бинарники baseline собраны на core-build (c444261); по сообщению владельца тесты вроде прошли, подробные логи ещё не проверены. Для нового режима нужны отдельная ручная сборка и интеграционные проверки. Настоящие резервы не генерировались.


## Этап 2: отдельная локальная devnet (не mainnet)

**Нативный профиль** `crypto-platform-devnet-native-v1`: единый формат блока 1.0, транзакции 1 и конфиденциального выхода 1 с самого genesis. Поля hardfork_id и исторического расписания нет. Профиль несовместим с обоими предыдущими devnet; не обновлять существующую цепочку в месте.

- Явный build flag FORK_DEVNET, собственный genesis nonce, новый network label и P2P UUID, получаемый из label и genesis hash. Старые отчёты v1 отклоняются.
- Независимые адресные префиксы, порты P2P 25321 / RPC 25322 / Stratum 25323, отдельные каталоги данных и peer cache. Совместимость с Zano не предполагается.
- Нет встроенных seed-нод и механизма checkpoints; все узлы проверяют и сохраняют полные транзакции; не принимаются их подписанные maintainer-записи; debug P2P-запросы выключены. Короткие alias запрещены. Предзагрузка базы, UPnP, встроенный NTP и загрузка whitelist отключены. ОС должна синхронизировать время самостоятельно.
- Никакой daemon без подготовленного genesis. Проверяются tx hash, block hash, сумма и выходы; кошельки не должны менять genesis на посторонний, сканирование genesis не использует таблицу адресов Zano. База другого genesis отклоняется без намеренного автоматического удаления.
- Временный premine 10 000 000 CPDEV (= 10^19 атомарных единиц). Имена, префиксы, порты, делимость и эмиссия пока **не финальные**. PoW/PoS, reward 1 монета за блок после genesis, минимальные возраст и ставки комиссий сохранены. С блока 0 действуют единые современные правила, включая fee burn. Genesis содержит конфиденциальные выходы и доказательства баланса и диапазона. Не ослаблять требования зрелости/decoys ради bootstrap. Проверить расходование конфиденциального genesis, первый PoW/PoS, выпуск, денежные типы (uint64 в отдельных суммах), assets и выбор веток. Не использовать как публичную сеть, не продавать монеты и не создавать реальный резерв.
- Не переносить старую базу или кошельки Zano. Не публиковать wallet seed, приватные ключи, пароль, wallet files, не использовать реальные средства. Для испытаний держать ноды в изолированной сети и RPC закрытым.

### Подготовка

Существующие `build/fork-devnet`, `build/fork-devnet-modern`, `$HOME/cp-devnet` и `$HOME/cp-devnet-modern` не трогать. Для современной сборки используются новые пути; не передавать старый BUILD_DIR, отчёт genesis, data-dir или wallet files. Нода отказывается открывать каталоги с legacy DB и не выполняет автоматическое отсечение несовместимой истории.

В корне репозитория, после подготовки BOOST_ROOT и OPENSSL_ROOT_DIR:

```bash
git submodule update --init --recursive -- contrib/jwt-cpp
check_dir=$(mktemp -d)
bash utils/fork/tests/legacy_boundary_test.sh
cmake -DTEST_DIR="$check_dir/config-tests" -P utils/fork/tests/configure_devnet_test.cmake
cmake -DOUTPUT="$check_dir/fork_devnet_build_config.h" -P utils/fork/configure-devnet.cmake
g++ -std=c++17 -Wall -Wextra -Werror -DFORK_DEVNET -I"$check_dir" utils/fork/tests/modern_protocol_config_test.cpp -o "$check_dir/config-test"
g++ -std=c++17 -Wall -Wextra -Werror utils/fork/tests/native_reward_accounting_test.cpp -o "$check_dir/reward-test"
"$check_dir/reward-test"
"$check_dir/config-test"
FORK_DEVNET=1 BUILD_JOBS=2 bash utils/fork/build-local.sh prepare
build/fork-devnet-native/src/cryptoplatformd --version
build/fork-devnet-native/src/cryptoplatform-wallet --version
```

Без отчёта daemon должен завершить запуск с ошибкой. Проверять только на свежем каталоге, без доступа к внешней сети:

```bash
umask 077
mkdir -p "$HOME/cp-devnet-native/node1"
build/fork-devnet-native/src/cryptoplatformd --data-dir "$HOME/cp-devnet-native/node1" --offline-mode
```

### Два одноразовых тестовых кошелька

```bash
umask 077
mkdir -p "$HOME/cp-devnet-native/wallets"
build/fork-devnet-native/src/cryptoplatform-wallet --offline-mode --generate-new-wallet="$HOME/cp-devnet-native/wallets/founder"
build/fork-devnet-native/src/cryptoplatform-wallet --offline-mode --generate-new-wallet="$HOME/cp-devnet-native/wallets/project"
```

Ввести пароль интерактивно. Из вывода сохранить **только публичные адреса**, не seed. У upstream simplewallet успешная команда генерации может завершаться ненулевым кодом: проверить наличие wallet-файлов и адрес. Затем:

```bash
read -r -p "Founder TEST public address: " founder
read -r -p "Project TEST public address: " project
printf '%s\t%s\n' 1000000000000000000 "$founder" 9000000000000000000 "$project" > "$HOME/cp-devnet-native/allocations.tsv"

build/fork-devnet-native/src/cryptoplatform-tool \
  --generate-fork-genesis "$HOME/cp-devnet-native/allocations.tsv" \
  --fork-genesis-total 10000000000000000000

grep -E '^(network|genesis_hash|atomic_total|matches_compiled_premine|output_count)=' "$HOME/cp-devnet-native/allocations.tsv.fork-genesis.txt"
```

Сохранить **один** отчёт, не генерировать заново для каждой ноды (ключ транзакции случаен, отчёты имеют разные genesis). Отчёт содержит публичные данные, а не ключи кошельков. Бинарники всех нод должны быть собраны из одного commit и с одним отчётом.

### Сборка с genesis

```bash
FORK_DEVNET=1 FORK_DEVNET_GENESIS_REPORT="$HOME/cp-devnet-native/allocations.tsv.fork-genesis.txt" \
  BUILD_JOBS=2 bash utils/fork/build-local.sh build
```

При смене отчёта CMake пересобирает зависимости от заголовка; изменение отчёта меняет сеть. Целевые проверки после сборки: genesis/hash, chain size 1, genesis и первый обычный блок (major 1, coinbase tx 1, без hardfork_id), расходование genesis после maturity, первый корректный PoS после формирования зрелых native confidential outputs с достаточными decoys, fee burn/активы и современный fork choice, отрицательная проверка старой сети/DB и restart. Две ноды с отдельными data-dir и портами, явными --add-priority-node, --use-only-priority-nodes и --allow-local-ip. Не повторять все уже пройденные HF0 smoke-сценарии без причины, но новый протокол требует этих целевых runtime-проверок. До успешных проверок не публиковать порты.

### Статус

Для нативного профиля предусмотрены CMake/Bash tests формата/отказа прежних отчётов, compile-time проверка версии 1 и bash syntax. Полная C++ сборка, сериализация с реальной криптографией и запуск сети на core-build остаются обязательным gate. Награда блока в RPC вычисляется по истории размеров блоков, а не по открытым суммам выходов или разнице эмиссии. `reward_known` / `last_block_reward_known` отличают неподтверждённое значение от известной награды; `amount_known` / `total_amount_known` обозначают скрытые суммы транзакций. Старый PoS-алгоритм и конструирование открытых, multisig и gateway входов удалены. Нативный codec использует allowlist входов, выходов, proof/signature/metadata и числовых ссылок на выходы. Запрещённые альтернативы удалены из реестра wire tags, чтение отклоняет их до разбора тела, запись отклоняет их до вывода тега. Разрешённые wire tags и порядок полей не изменены. Удалены старые sender/receiver payload structures, пустая legacy signature, типы старого multisig, escrow/HTLC, их wallet/RPC/GUI handlers, таблица multisig, устаревшие миграции БД и исторические исключения Zano, старый индекс genesis. Нативные wire tags актуальных входов, выходов и доказательств сохранены. Из production-типов, Boost-архивов, wire codec и helpers физически удалены открытые входы и выходы, NLSAG и вложенный тип цели открытого выхода; старые теги проверяются напрямую байтами. RPC больше не публикует transactions_volume_per_day: объёмы конфиденциальны. Количество транзакций сохранено. Нативный CTest включает 13 C++ регрессий и два запуска известных hash vectors, в том числе проверку криптографических доказательств, удалённых тегов и конфигурации версии 1. Исторические тестовые генераторы не перенесены, полная linked C++ проверка ещё не выполнена. Версии при formation=114: blockchain DB 129.3, wallet state 180, mempool archive 148, P2P archive 130, peerlist 121; несовместимая DB отклоняется без удаления данных. Для новой сборки используйте отдельные data-dir и новые шаблоны offline signing/Ionic Swap. Старые wallet-файлы не удаляйте: новый формат не открывает их, восстановите ключи из seed или сохраните их предыдущей версией; состояние пересинхронизируется в новой сети. Устаревший Qt layout и WebChannel удалены; будущий интерфейс строится на нативном API.


## Proof Anchor v1 (native devnet)

A permanent application commitment, independent of mining/staking. The
existing signed transaction prefix carries one `extra_user_data` envelope:
ASCII `CPPA`, byte `01`, 32 nonzero root bytes (37 payload bytes total; no
new transaction variant). This reserved prefix is validated even for raw
transactions; coinbase, separate signature mode and zero-fee anchors are
rejected. Other user data does not become an anchor.

The application builds its own batch of salted commitments, according to the
proof specification in the documentation repository. No application SDK or
Merkle implementation is required by the node. Scopes and canonical source
bytes are application-defined. Keep bytes, nonce
and inclusion path off-chain. Use the root's 64-character hex representation
as optional `proof_anchor_root` in wallet JSON-RPC `transfer` with ordinary
destinations (a self-transfer is sufficient), normal fees and maturity/mixins.
This is not a new fee-free transaction class. A watch-only wallet must still
have its unsigned transaction signed and broadcast.

Daemon JSON-RPC method `get_proof_anchor` takes `tx_hash` and returns
`status`, `root`, `block_hash`, `genesis_hash`, `height`, `confirmations`.
Only an inclusion in the current main-chain block is reported as OK.
Missing/pooled/rolled-back/non-anchor transactions return NOT_FOUND. A verifier
must check the expected genesis, root, confirmations and current inclusion
using a trusted or independently validated daemon. An application-side Merkle
verifier is not a consensus verifier or a verifier of external events. The protocol
does not guarantee an exact timestamp, identity, delivery, ownership, or
quality of a service. Do not store raw documents or personal data in extra.

Offline test commands:
```bash
g++ -std=c++17 -Wall -Wextra -Werror utils/fork/tests/proof_anchor_codec_test.cpp -o "$check_dir/anchor-test"
"$check_dir/anchor-test"
```

Integration gate after full build: use fresh isolated native devnet, mature
confidential outputs, use wallet transfer to anchor a batch, mine/confirm,
retrieve and compare its root with a known test vector; negative cases (bad envelope,
unsupported version, coinbase, separate signature, zero fee), restart/reorg
and expiry policy. The native decoy route no longer selects bare amounts, and
legacy bare export and sweep RPC/CLI were removed. The old selector fields in
the decoy RPC are retained solely for explicit rejection. The native variants no longer contain the clear-amount alternatives. The historical test generators still require migration; a full clean build and native CTest run remain gates.


## Native Payment ID и Wallet RPC

- Идентификатор платежа принадлежит конкретному конфиденциальному выходу, а не всей транзакции. Integrated address содержит ровно 8 байт (16 hex-символов), не все нули; отсутствие ID кодируется нулём. Порядок байтов little-endian. Старые короткие и длинные идентификаторы, нулевой integrated ID и сервисное вложение `P` отклоняются. Отдельные ID разных получателей в одном переводе допустимы.
- Обычный перевод, sweep, выпуск активов, cold signing и история используют нативные ID. Sweep записывает ID только в выходы получателя, не в сдачу. Кошелёк запрещает создание платежей самому себе с ID; при сканировании внешне созданной валидной транзакции игнорирует такие ID, но учитывает реальные средства.
- Wallet RPC: `get_recent_txs_and_info` и `search_for_transactions` используют актуальный schema `wallet_transfer_info` с `subtransfers_by_pid`. Суффиксные методы `get_recent_txs_and_info2/3`, `search_for_transactions2` и старые структуры удалены. Поля transfer.payment_id и sweep_below.payment_id_hex больше не принимаются; для transfer используйте destination.payment_id или integrated address.
- RPC блока публикует `cumulative_diff_precise_adjusted` (для типа PoW/PoS), а не устаревшую общую метрику. Формула выбора цепочки не изменена.
- Проверен автономный native_payment_id_test с UBSan. Проверки integrated-address round-trip, отклонения сервиса P в extra/attachment, полноценный перевод/sweep и пересканирование на native devnet требуют linked сборки и runtime gate.

Полная инвентаризация унаследованного кода и оставшихся блокирующих работ: [LEGACY_AUDIT.md](LEGACY_AUDIT.md).


### Нативное шифрование и строгие RPC

- ChaCha8 удалён из production; новый формат CPA1 использует OpenSSL ChaCha20-Poly1305, HKDF-SHA256, случайный nonce и аутентификацию контекста. Старые payload и файлы offline signing/Ionic Swap не принимаются.
- Комментарии и private service attachments шифруются единым форматом. Изолированное вложение требует полноценного ключа траты; watch-only его не видит. Добавление изолированных вложений при доподписании не поддерживается. Обычное зашифрованное дополнение требует существующего конверта ключа.
- Защищённый паролем seed: scrypt, случайная соль, AEAD, 62 слова. Незащищённый 26-словный seed сохраняет ключи и формат. Перед заменой бинарников экспортируйте незашифрованный seed старым кошельком в безопасной офлайн-среде; старый защищённый seed новый кошелёк не восстановит. Не удаляйте старый кошелёк, его ключи или данные.
- Убраны устаревшие поля абсолютной блокировки и транзакционного payment ID. Созревание выходов, политика PoS и per-destination payment ID остаются.
- Изменились сетевой идентификатор и форматы хранения (DB 129.3, wallet 180, pool 148): новая отдельная data-dir, без миграции старого devnet.
- В предыдущей ревизии самостоятельные C++17 тесты (8, UBSan) и проверки генератора прошли. Python заменён на CMake/Bash, новый генератор проверяется единым CTest. Новая linked проверка транзакционных payload, seed и прежние linked проверки ещё не запущены. Полная сборка и интеграционный devnet остаются gate; не готово для mainnet.

### Native release identity and wallet service API

Собственный build сообщает версию **1.0.0.1[commit]**, а не 2.2.3.609.
Бинарники: `cryptoplatformd`, `cryptoplatform-wallet`, `cryptoplatform-tool`.
Названия CMake targets не меняются. Запустите сборку в новом BUILD_DIR,
чтобы не перепутать прежние исполняемые файлы с новыми.

Удалены Qt/WebChannel, upstream UI gitlink и устаревшие внешние примеры,
исторический генератор, чужие governance proposals и упаковочные ресурсы.
Сохранены compact/auditable адреса (те же байты), действующий hybrid fork
choice, Proof Anchor и все используемые криптографические контракты.

Wallet RPC предназначен для server-to-server: запросы с заголовком Origin
(в том числе пустым или null) отклоняются. Не используйте браузер для прямого
обращения к wallet RPC. JWT HS256 передаётся только в заголовке
`CryptoPlatform-Access-Token`, стандартная JWT base64url кодировка, claims
`body_hash` (SHA-256 точных байтов HTTP body), уникальный `salt`, `exp`.
Прежний токен/заголовок расширения и опция отключения его проверки удалены.
Используйте HTTPS/private transport при удалённом доступе, не публикуйте wallet RPC.
Старые ключи/данные не удаляются; wire version, genesis и schedules неизменны.

- [Инвентаризация зависимостей](DEPENDENCIES.md)
- [Единый integration gate](NATIVE_INTEGRATION_GATE.md)


### Финальный пакет очистки native v1

PoS действует с genesis; активационные высоты и порог номера сборки Zano
удалены. Сетевой идентификатор строится с доменом native-ring-policy-v1.
Выходы индексируются единым конфиденциальным индексом. JSON RPC использует
/json_rpc, submitblock принимает объект b/explicit_txs, get_confidential_output
принимает index. Для файлов кошелька, локального конфига и wallet-data RPC
применяется CPA1; пароль локального файла обрабатывается scrypt и случайной
солью, архив кошелька аутентифицируется целиком последовательностью записей.
Не включайте старые данные в новую сеть. Все связанные проверки собраны
в NATIVE_INTEGRATION_GATE.md.

### Единый режим полного узла

Удалены checkpoints, irreversible pruning, сокращённые P2P-поля и оба
обхода проверки (mempool и Stratum). Все узлы проверяют подписи и
доказательства, хранят полные транзакции; опции non-pruning и
stratum-always-online больше не существуют. Поле transfer.service_entries_permanent
удалено: обычные service entries всегда сохраняются как attachments.
Нативные wire-версии блока/транзакции остаются 1. Форматы архивов
фиксированы, без переходов на старые схемы. Сборка и тесты не требуют Python.
CPA1 не менялся в этом проходе. См. единый интеграционный gate.

### Единая проверка ссылок на выходы и режим RPC

Основная и альтернативная цепочки проверяют выходы через общий валидатор:
mix_attr, минимальный размер кольца, ключ выхода, возраст, зрелость coinbase.
В альтернативной ветке сохраняется признак coinbase; проверяется точная высота
кандидата и высота всех источников, включая выходы из альтернативных блоков.
Для PoS действует одинаковая граница последнего PoW; обычные альтернативные
транзакции дополнительно проверяют attachments и explicit asset IDs.
Удалены неиспользуемые CLSAG-GG и GGXG; активные алгоритмы и их домены сохранены.

Для локального одноузлового devnet достаточно --offline-mode с RPC на
127.0.0.1 (или ::1). Отдельный флаг игнорирования синхронизации удалён;
daemon_network_state=6 означает offline, а не online. Узлы в P2P-сети
должны реально синхронизироваться. Внешний Wallet RPC требует JWT;
пароли новых/восстановленных кошельков, их смена и watch-only export
проверяются по существующей политике. Проверка подписи возвращает только status.


### Единый движок хранения

LMDB — единственный движок для базы блокчейна и mempool. Селектор, параметр
`--db-engine`, альтернативный MDBX и его сборочные цели удалены. Форматы
данных, версии архивов, genesis, network ID и правила консенсуса не менялись.
Сохраняются текущие каталоги `forknative-blockchain_lmdb_v4` и
`forknative-poolstate_lmdb_v1`. Если в конфигурации ноды был параметр
`db-engine`, удалите его. Данные прежнего MDBX не мигрируются и не
удаляются; сохраните их отдельно. Для полного native integration gate
нужны проверка запуска LMDB, перезапуск и повторное открытие данных.
