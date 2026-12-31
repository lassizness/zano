# Инвентаризация унаследованного кода — native v1

Дата: 31.12.2026. База аудита: `c2af1ec349710dc1e1e475a5a9a3869cde6a8ac4`.
Это один пакет чистки, не серия отдельных косметических изменений.

## Границы проверки

Инвентаризировано дерево Git: 1401 запись (1258 blobs, 139 директорий,
4 gitlinks). 691 файл исходников, тестов и собственных текстовых ресурсов
в рабочем слепке. Внешние библиотеки, бинарные ресурсы, большие наборы
криптографических векторов и содержимое отдельных git-submodules не
переписывались и не проверялись построчно. Полная связанная компиляция на
этом слепке недоступна: требуется подготовленный toolchain с Boost >= 1.83,
OpenSSL, CMake и pinned vendor submodules.

## Удалено и изменено

| Область | Изменение |
|---|---|
| Сетевые профили | Только native devnet; старые mainnet/testnet ветки конфигурации, seed-списки, ключи управления Zano и старый массив genesis удалены. |
| Консенсус / wire | Сохранена версия 1, актуальные конфиденциальные типы и proofs, PoW/PoS (Zarcanum), Proof Anchor, native genesis; исторических эпох нет. Идентификаторы retired сервисов P/W отвергаются. |
| P2P | Удалены унаследованные подписанные maintainer alerts и удалённые debug-команды, соответствующие поля handshake и peer-архива. Локальная диагностика остаётся. |
| Хранение | Нет предзагрузки чужой базы, автоматического удаления старых БД и повторной инициализации несовместимого pool. Старые данные сохраняются. |
| RPC | Один `get_confidential_decoys` (JSON и bin); старые random-outs API убраны. Один протокол синхронизации, с явным `protocol_version=1` и опцией включения proofs. Старые селекторы декоев отклоняются. |
| Кошелёк | Удалены wrapping/custody W, удалённый whitelist и его архив/URL/CLI/GUI; остаются локальные и собственные активы. Нет старого приложения для чтения неаутентифицированного GUI config. |
| Сборка | Только ручной native build; удалены upstream Actions, Docker/snap, релизные upload-скрипты, старые Windows/Qt конфигураторы, upstream signer keys и premine manifest. GUI не собирается и не подтягивается для CLI. |
| Граничные тесты | Проверка запрещённых RPC/типов, формата v1, retired service W/P, отказа от чужих адресов; проверка source boundary в native CTest. |

Параметры эмиссии и получатели genesis этим пакетом не меняются.
В версии 111 formation: blockchain DB compatibility 125.3, mempool
archive 144, peer storage archive 127, wallet archive 176. Прежние
значения 117.3/136 в документации были арифметикой другого formation.
Несовместимые файлы не удалять; чистое состояние devnet создавать
отдельно, сохранить ключи и резервные копии.

## Полный известный реестр оставшейся работы

Это список известных границ, а не утверждение, что все они уже исправлены.
Нельзя автоматически вырезать то, что используется текущими функциями.

1. **Активное шифрование**: `src/crypto/chacha.h`,
   `src/wallet/wallet2.cpp` (offline sign/submit и Ionic Swap),
   `src/currency_core/currency_format_utils.cpp` (append-mode).
   `chacha_crypt_legacy` с фиксированным IV всё ещё задействован в этих
   трактах. Отдельный переход на аутентифицированный nonce-based формат,
   с согласованным encoder/decoder и отрицательными тестами, необходим
   до production. Это не мёртвый код. Не менять криптографический
   domain separation (в т.ч. строки ZANO_HDS), native asset ID,
   ключевые формулы или seed-словарь вслепую.
2. **Остатки явной границы отказа**: unlock_time в параметрах
   формирования/публичном состоянии кошелька, retired selectors
   `input_amount/global_offsets/ring_size` в decoy request. Они не
   активируют старый формат; ненулевые значения отклоняются на
   действующих путях. Финальное удаление полей требует согласованного
   пересмотра API, архива и тестов, чтобы старый запрос не превратился
   в успешно обработанный запрос с незаметно отброшенными параметрами.
3. **GUI и вспомогательные клиентские поверхности**: отдельный gitlink
   `src/gui/qt-daemon/layout` (upstream UI), `src/gui/qt-daemon`,
   `resources/app_icon.svg`, упаковочные ресурсы `utils/Zano*`,
   `utils/macosx_*`, `utils/macos_*`, `utils/JS`,
   API samples/munin plugins. GUI запрещён в native CMake, CLI не
   требует его submodule. Нужен отдельный согласованный native UI,
   обновление примеров и метрик. Не вырезается рабочая JWT-аутентификация
   лишь потому, что её HTTP заголовок имеет историческое имя.
4. **Исторические генераторы и тесты**: native target их не компилирует.
   Сохраняются полезные исходные сценарии (negative consensus, double
   spend, reorg/rollback, PoS, asset accounting, alias, swap, wallet),
   чтобы портировать их на native fixtures, а не потерять покрытие.
   Вырезать исторические activation tests вместе с генератором после
   переноса полезных случаев. Перечень файлов, найденных статическим
   поиском старых форматов/правил, приведён ниже.
5. **Название проекта/артефактов и версия продукта**: названия CMake
   target, бинарника zanod, символы криптографии, build metadata,
   авторские указания. Нативный wire уже v1; версия программы и
   версии архивов не являются hardfork schedule. Собственное имя
   артефактов и стабильный выпуск согласовать на этапе упаковки.
   MIT-атрибуцию и авторские уведомления сохранять.
6. **Вендоры**: `contrib`, gtest, 3 pinned vendor submodules,
   внешние криптографические тест-векторы; отдельное dependency/security
   review, не удаление исходных лицензий.
7. **Критерий закрытия native core**: связанная сборка daemon,
   simplewallet, connectivity_tool, полный native CTest, новая чистая
   сеть, совпадение genesis и синхронизация, переводы/fee/sweep,
   сохранение состояния, PoS, assets/Ionic, Proof Anchor,
   конкурирующие ветки и rollback. Эти проверки на текущем пакете
   ещё не выполнены. До этого пакет остаётся draft, без merge/deploy.

## Выполненные проверки

- Шесть самостоятельных C++17 регрессий, assert включён, UBSan: PASS.
- Python configure-devnet: 3/3; source boundary: 3/3.
- Bash syntax, diff whitespace, статическое сопоставление удалённых
  символов и баланс скобок: выполнено; не заменяет линковку.

## Исторические файлы, обнаруженные статическим поиском

- `tests/core_tests/alias_tests.cpp`
- `tests/core_tests/attachment_isolation_encryption_test.cpp`
- `tests/core_tests/block_reward.cpp`
- `tests/core_tests/block_validation.cpp`
- `tests/core_tests/block_validation.h`
- `tests/core_tests/chain_switch_1.cpp`
- `tests/core_tests/chain_switch_pow_pos.cpp`
- `tests/core_tests/chaingen.cpp`
- `tests/core_tests/chaingen.h`
- `tests/core_tests/chaingen_args.cpp`
- `tests/core_tests/chaingen_helpers.h`
- `tests/core_tests/chaingen_main.cpp`
- `tests/core_tests/checkpoints_tests.cpp`
- `tests/core_tests/daemon_rpc.cpp`
- `tests/core_tests/double_spend.inl`
- `tests/core_tests/emission_test.cpp`
- `tests/core_tests/hard_fork_1.cpp`
- `tests/core_tests/hard_fork_1.h`
- `tests/core_tests/hard_fork_1_bad_pos_source.cpp`
- `tests/core_tests/hard_fork_1_bad_pos_source.h`
- `tests/core_tests/hard_fork_1_consensus_test.cpp`
- `tests/core_tests/hard_fork_1_consensus_test.h`
- `tests/core_tests/hard_fork_2.cpp`
- `tests/core_tests/hard_fork_2.h`
- `tests/core_tests/hard_fork_4.cpp`
- `tests/core_tests/hard_fork_4.h`
- `tests/core_tests/hard_fork_5.cpp`
- `tests/core_tests/hard_fork_6.cpp`
- `tests/core_tests/integer_overflow.cpp`
- `tests/core_tests/ionic_swap_tests.cpp`
- `tests/core_tests/isolate_auditable_and_proof.cpp`
- `tests/core_tests/mixin_attr.cpp`
- `tests/core_tests/multiassets_test.cpp`
- `tests/core_tests/multiassets_test.h`
- `tests/core_tests/offers_test.cpp`
- `tests/core_tests/parallel/tests_distribution_entry.h`
- `tests/core_tests/pos_basic_tests.cpp`
- `tests/core_tests/pos_block_builder.cpp`
- `tests/core_tests/pos_block_builder.h`
- `tests/core_tests/pos_fuse_test.cpp`
- `tests/core_tests/pos_validation.cpp`
- `tests/core_tests/transaction_tests.cpp`
- `tests/core_tests/tx_builder.h`
- `tests/core_tests/tx_validation.cpp`
- `tests/core_tests/tx_validation.h`
- `tests/core_tests/wallet_rpc_tests.cpp`
- `tests/core_tests/wallet_rpc_tests.h`
- `tests/core_tests/wallet_tests.cpp`
- `tests/core_tests/zarcanum_test.cpp`
- `tests/functional_tests/core_concurrency_test.cpp`
- `tests/functional_tests/transactions_flow_test.cpp`
- `tests/functional_tests/transactions_generation_from_blockchain.cpp`
- `tests/performance_tests/check_ring_signature.h`
- `tests/performance_tests/is_out_to_acc.h`
- `tests/performance_tests/multi_tx_test_base.h`
- `tests/unit_tests/basic_struct_packing.cpp`


## Дополнение: native encryption / RPC boundary

Production ChaCha8 stream, legacy wrappers and obsolete encryption filters removed.
Active payload paths, offline signing, swap contexts and protected mnemonic backups use
OpenSSL AEAD with purpose separation. The old protected mnemonic format is refused;
unprotected 26-word backups still recover the same keys. Removed absolute-lock fields
through wallet, CLI, RPC, GUI adapter and constructor types; mandatory output maturity
and PoS remain. Removed obsolete decoy selectors and transaction-wide payment ID
parameters; strict field checks apply to affected requests. Isolated payload append is
not supported; appending private payload requires an existing authenticated key envelope.

Native archive versions: DB 126.3, wallet 177, pool 145; new network UUID derivation
separates the new wire profile from earlier devnet binaries. Use separate data directories.
Standalone AEAD/RPC helper tests plus six existing standalone C++ tests passed under
UBSan. Python boundary/configuration tests passed. Linked transaction, actual
serializer integration, full build and running devnet remain unverified. Historical
upstream fixtures and GUI submodule are still pending dedicated port/removal; the
source boundary check is not a claim that the repository contains no legacy code.
