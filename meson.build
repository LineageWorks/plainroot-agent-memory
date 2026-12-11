project(
  'plainroot-agent-memory',
  'cpp',
  version: '0.1.0',
  license: 'GPL-3.0-or-later',
  license_files: ['LICENSE'],
  meson_version: '>= 1.3.0',
  default_options: [
    'warning_level=3',
    'cpp_std=c++20',
  ],
)

plainroot_core = dependency('plainroot-core', version: '>= 0.6.0')
sqlite = dependency('sqlite3', version: '>= 3.24.0')
nlohmann_json = dependency('nlohmann_json', version: '>= 3.10.0')
python3 = find_program('python3')

private_inc = include_directories('src')
memory_store = static_library(
  'plainroot-agent-memory-private',
  'src/memory_store.cpp',
  'src/protocol.cpp',
  include_directories: private_inc,
  dependencies: [sqlite, nlohmann_json],
  install: false,
)
memory_store_dep = declare_dependency(
  link_with: memory_store,
  include_directories: private_inc,
  dependencies: [sqlite, nlohmann_json],
)

daemon = executable(
  'plainroot-agent-memoryd',
  'src/daemon_main.cpp',
  'src/unix_server.cpp',
  'src/paths.cpp',
  include_directories: private_inc,
  dependencies: [plainroot_core, memory_store_dep],
  install: true,
)

client = executable(
  'plainroot-memory',
  'src/client_main.cpp',
  'src/client_output.cpp',
  'src/handoff_template.cpp',
  'src/unix_client.cpp',
  'src/paths.cpp',
  'src/usage_log.cpp',
  include_directories: private_inc,
  dependencies: [plainroot_core, nlohmann_json],
  install: true,
)

service_config = configuration_data()
service_config.set(
  'bindir',
  join_paths(get_option('prefix'), get_option('bindir')),
)
service_unit = configure_file(
  input: 'data/systemd/user/plainroot-agent-memory.service.in',
  output: 'plainroot-agent-memory.service',
  configuration: service_config,
)
install_data(
  service_unit,
  install_dir: join_paths(get_option('datadir'), 'systemd', 'user'),
)
install_data(
  'README.md',
  'CHANGELOG.md',
  'docs/mvp-scope.md',
  'docs/protocol-v1.md',
  'docs/project-conventions.md',
  'docs/usage-logging.md',
  'docs/capitalism-game-root-pilot.md',
  install_dir: join_paths(get_option('datadir'), 'doc', 'plainroot-agent-memory'),
)
install_data(
  '.agents/skills/plainroot-agent-memory/SKILL.md',
  install_dir: join_paths(get_option('datadir'), 'plainroot-agent-memory',
                           'codex-skill', 'plainroot-agent-memory'),
)
install_data(
  'LICENSE',
  install_dir: join_paths(get_option('datadir'), 'licenses',
                           'plainroot-agent-memory'),
)

store_test = executable(
  'plainroot-agent-memory-store-test',
  'tests/store_test.cpp',
  include_directories: private_inc,
  dependencies: memory_store_dep,
)
test('private memory storage lifecycle', store_test)

protocol_test = executable(
  'plainroot-agent-memory-protocol-test',
  'tests/protocol_test.cpp',
  include_directories: private_inc,
  dependencies: memory_store_dep,
)
test('versioned memory request protocol', protocol_test)

client_output_test = executable(
  'plainroot-agent-memory-client-output-test',
  'tests/client_output_test.cpp',
  'src/client_output.cpp',
  include_directories: private_inc,
  dependencies: nlohmann_json,
)
test('compact memory client output', client_output_test)

handoff_template_test = executable(
  'plainroot-agent-memory-handoff-template-test',
  'tests/handoff_template_test.cpp',
  'src/handoff_template.cpp',
  include_directories: private_inc,
)
test('memory handoff template fields', handoff_template_test)

test(
  'memory CLI compact filters',
  python3,
  args: [files('tests/client_cli_test.py'), daemon, client],
)

test(
  'memory CLI consistent bounded exports',
  python3,
  args: [files('tests/export_cli_test.py'), daemon, client],
)

socket_test = executable(
  'plainroot-agent-memory-socket-test',
  'tests/socket_test.cpp',
  'src/unix_client.cpp',
  include_directories: private_inc,
  dependencies: nlohmann_json,
)
test('private Unix socket service lifecycle', socket_test, args: [daemon])
