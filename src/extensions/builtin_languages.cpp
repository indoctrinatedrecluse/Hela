#include "extensions/builtin_extensions.hpp"

namespace hela::ext::builtin {

std::vector<ExtensionManifest> builtinLanguageManifests() {
    std::vector<ExtensionManifest> out;

    out.push_back(manifest(
        "hela.cpp", "C/C++ Language Support", "Language",
        "Tree-sitter C++ folds, clangd language server and MSVC/Clang/GCC toolchain support.", 10,
        {language("cpp", "C/C++",
                  {".c", ".h", ".cpp", ".cc", ".cxx", ".hpp", ".hh", ".hxx", ".inl", ".ipp", ".tpp",
                   ".ixx", ".cppm"},
                  {}, "cpp", {"cl", "clang", "gcc"}, {"cmake", "ninja", "make", "clang-tidy", "clang-format"},
                  {"clangd", "ccls"})},
        {
            snippet("cpp", "main", "main()", "int main(int argc, char** argv) {\n    ${1:return 0;}\n}\n"),
            snippet("cpp", "for", "for loop", "for (${1:int i = 0}; ${2:i < n}; ${3:++i}) {\n    ${4}\n}\n"),
            snippet("cpp", "class", "class", "class ${1:Name} {\npublic:\n    ${2:${1:Name}() = default;}\nprivate:\n    ${3}\n};\n"),
            snippet("cpp", "struct", "struct", "struct ${1:Name} {\n    ${2}\n};\n"),
            snippet("cpp", "inc", "#include", "#include <${1:iostream}>${0}\n"),
            snippet("cpp", "lambda", "lambda", "[${1:&}](${2:auto&& value}) {\n    ${3}\n}"),
            snippet("cpp", "switch", "switch", "switch (${1:value}) {\ncase ${2:0}:\n    ${3:break;}\ndefault:\n    break;\n}\n"),
            snippet("cpp", "template", "function template",
                    "template <typename ${1:T}>\n${2:auto} ${3:name}(${4:T value}) -> ${5:void} {\n    ${6}\n}\n"),
        }));

    out.push_back(manifest(
        "hela.csharp", "C# Language Support", "Language",
        "C# syntax, OmniSharp/csharp-ls language servers, .NET SDK detection and snippets.", 10,
        {language("csharp", "C#", {".cs", ".csx"}, {}, "csharp", {"dotnet", "csc", "msbuild"},
                  {"dotnet-format", "csharpier", "dotnet"}, {"omnisharp", "csharp-ls"})},
        {
            snippet("csharp", "class", "class", "public class ${1:Name}\n{\n    ${2}\n}\n"),
            snippet("csharp", "main", "Main method",
                    "static void Main(string[] args)\n{\n    ${1:Console.WriteLine(\"Hello, Helheim\");}\n}\n"),
            snippet("csharp", "prop", "auto property", "public ${1:string} ${2:Name} { get; set; } = ${3:default!};"),
            snippet("csharp", "record", "record", "public record ${1:Name}(${2:string Value});\n"),
            snippet("csharp", "async", "async method",
                    "public async Task<${1:bool}> ${2:RunAsync}(CancellationToken cancellationToken = default)\n{\n    ${3:await Task.Yield();}\n    return ${4:true};\n}\n"),
            snippet("csharp", "foreach", "foreach", "foreach (var ${1:item} in ${2:items})\n{\n    ${3}\n}\n"),
            snippet("csharp", "try", "try/catch", "try\n{\n    ${1}\n}\ncatch (${2:Exception} ex)\n{\n    ${3:Console.Error.WriteLine(ex);}\n}\n"),
            snippet("csharp", "linq", "LINQ query",
                    "var ${1:result} = ${2:source}\n    .Where(${3:x => x != null})\n    .Select(${4:x => x})\n    .ToList();\n"),
        }));

    out.push_back(manifest(
        "hela.java", "Java Language Support", "Language",
        "Java syntax, Eclipse JDT LS language server, JDK/Maven/Gradle detection and snippets.", 10,
        {language("java", "Java", {".java"}, {}, "java", {"javac", "java"}, {"gradle", "mvn", "java"},
                  {"jdtls"})},
        {
            snippet("java", "class", "class", "public class ${1:Name} {\n    ${2}\n}\n"),
            snippet("java", "main", "main method",
                    "public static void main(String[] args) {\n    ${1:System.out.println(\"Hello, Helheim\");}\n}\n"),
            snippet("java", "method", "method",
                    "public ${1:void} ${2:name}(${3:String value}) {\n    ${4}\n}\n"),
            snippet("java", "record", "record", "public record ${1:Name}(${2:String value}) {}\n"),
            snippet("java", "try", "try-with-resources",
                    "try (${1:var resource} = ${2:open()}) {\n    ${3}\n}\ncatch (${4:Exception} ex) {\n    ${5}\n}\n"),
            snippet("java", "for", "for-each", "for (${1:var item} : ${2:items}) {\n    ${3}\n}\n"),
            snippet("java", "stream", "stream pipeline",
                    "List<${1:String}> ${2:result} = ${3:items}.stream()\n    .filter(${4:item -> true})\n    .map(${5:item -> item})\n    .toList();\n"),
            snippet("java", "spring", "Spring controller",
                    "@RestController\n@RequestMapping(\"/${1:api}/${2:items}\")\npublic class ${3:ItemController} {\n    @GetMapping\n    public List<${4:Item}> list() {\n        return ${5:service.findAll()};\n    }\n}\n"),
        }));
    out.push_back(manifest(
        "hela.javascript", "JavaScript Language Support", "Language",
        "JavaScript/JSX syntax, TypeScript LS, ESLint/Prettier tooling and ES2024 snippets.", 10,
        {language("javascript", "JavaScript",
                  {".js", ".mjs", ".cjs", ".jsx"}, {}, "javascript", {"node"},
                  {"npm", "npx", "pnpm", "yarn", "bun", "eslint", "prettier", "biome"},
                  {"typescript-language-server"})},
        {
            snippet("javascript", "func", "function", "function ${1:name}(${2:args}) {\n    ${3}\n}\n"),
            snippet("javascript", "arrow", "arrow function",
                    "const ${1:name} = (${2:args}) => {\n    ${3}\n};\n"),
            snippet("javascript", "class", "class", "class ${1:Name} {\n    constructor(${2}) {\n        ${3}\n    }\n}\n"),
            snippet("javascript", "async", "async function",
                    "async function ${1:name}(${2:args}) {\n    ${3}\n}\n"),
            snippet("javascript", "import", "import", "import { ${2:name} } from '${1:module}';${0}\n"),
            snippet("javascript", "log", "console.log", "console.log(${1:value});${0}\n"),
            snippet("javascript", "try", "try/catch", "try {\n    ${1}\n} catch (error) {\n    console.error(error);\n}\n"),
            snippet("javascript", "fetch", "fetch request",
                    "const response = await fetch('${1:url}', {\n    method: '${2:GET}',\n    headers: { 'Content-Type': 'application/json' },\n});\nconst data = await response.json();\n"),
        }));

    out.push_back(manifest(
        "hela.typescript", "TypeScript Language Support", "Language",
        "TypeScript/TSX syntax, TypeScript LS, tsc/bun/deno runtimes and typed snippets.", 10,
        {language("typescript", "TypeScript", {".ts", ".mts", ".cts", ".tsx"}, {}, "typescript",
                  {"tsc", "node", "bun", "deno"},
                  {"tsx", "ts-node", "eslint", "prettier", "biome"}, {"typescript-language-server"})},
        {
            snippet("typescript", "interface", "interface", "export interface ${1:Name} {\n    ${2:id: string;}\n}\n"),
            snippet("typescript", "type", "type alias", "export type ${1:Name} = {\n    ${2:value: string;}\n};\n"),
            snippet("typescript", "func", "typed function",
                    "export function ${1:name}(${2:value: string}): ${3:void} {\n    ${4}\n}\n"),
            snippet("typescript", "arrow", "typed arrow function",
                    "export const ${1:name} = (${2:value: string}): ${3:void} => {\n    ${4}\n};\n"),
            snippet("typescript", "class", "typed class",
                    "export class ${1:Name} {\n    constructor(private readonly ${2:value}: string) {}\n}\n"),
            snippet("typescript", "async", "async typed function",
                    "export async function ${1:name}(${2:args}): Promise<${3:void}> {\n    ${4}\n}\n"),
            snippet("typescript", "enum", "enum", "export enum ${1:Name} {\n    ${2:First} = 'first',\n}\n"),
            snippet("typescript", "guard", "type guard",
                    "function is${1:Thing}(value: unknown): value is ${2:Thing} {\n    return typeof value === 'object' && value !== null;\n}\n"),
        }));
    out.push_back(manifest(
        "hela.python", "Python Language Support", "Language",
        "Python syntax, pylsp/Pyright language servers, interpreter detection and Ruff/mypy tooling.", 10,
        {language("python", "Python", {".py", ".pyw", ".pyi"}, {}, "python", {"python"},
                  {"pip", "uv", "poetry", "ruff", "mypy", "flake8", "black", "pylint", "pytest"},
                  {"pylsp", "pyright-langserver"})},
        {
            snippet("python", "main", "if __name__ == '__main__'", "if __name__ == \"__main__\":\n    ${1:main()}\n"),
            snippet("python", "def", "function", "def ${1:name}(${2:args}) -> ${3:None}:\n    \"\"\"${4:Docstring.}\"\"\"\n    ${5:pass}\n"),
            snippet("python", "class", "class",
                    "class ${1:Name}:\n    \"\"\"${2:Docstring.}\"\"\"\n\n    def __init__(self, ${3:value}) -> None:\n        self.${3:value} = ${3:value}\n"),
            snippet("python", "dataclass", "dataclass",
                    "@dataclass(frozen=True)\nclass ${1:Name}:\n    ${2:value: str}\n"),
            snippet("python", "try", "try/except",
                    "try:\n    ${1}\nexcept ${2:Exception} as error:\n    ${3:raise}\n"),
            snippet("python", "with", "with open",
                    "with open(${1:path}, \"r\", encoding=\"utf-8\") as handle:\n    ${2:data = handle.read()}\n"),
            snippet("python", "for", "for loop", "for ${1:item} in ${2:items}:\n    ${3:print(item)}\n"),
            snippet("python", "listcomp", "list comprehension",
                    "${1:result} = [${2:transform(item)} for item in ${3:items} if ${4:condition}]\n"),
            snippet("python", "async", "async function",
                    "async def ${1:name}(${2:args}) -> ${3:None}:\n    ${4:pass}\n"),
            snippet("python", "test", "pytest test", "def test_${1:name}() -> None:\n    assert ${2:True}\n"),
        }));

    out.push_back(manifest(
        "hela.rust", "Rust Language Support", "Language",
        "Rust syntax, rust-analyzer LSP, rustc/cargo detection and ownership-friendly snippets.", 10,
        {language("rust", "Rust", {".rs"}, {}, "rust", {"rustc", "cargo"},
                  {"rustfmt", "cargo-clippy", "cargo"}, {"rust-analyzer"})},
        {
            snippet("rust", "main", "fn main()", "fn main() {\n    ${1:println!(\"Hello, Helheim\");}\n}\n"),
            snippet("rust", "fn", "function", "fn ${1:name}(${2:value: &str}) -> ${3:()} {\n    ${4}\n}\n"),
            snippet("rust", "struct", "struct", "#[derive(Debug, Clone)]\npub struct ${1:Name} {\n    pub ${2:value}: ${3:String},\n}\n"),
            snippet("rust", "impl", "impl block",
                    "impl ${1:Name} {\n    pub fn new(${2:value}: ${3:String}) -> Self {\n        Self { ${2:value} }\n    }\n}\n"),
            snippet("rust", "enum", "enum", "pub enum ${1:Name} {\n    ${2:Variant},\n}\n"),
            snippet("rust", "trait", "trait", "pub trait ${1:Name} {\n    fn ${2:run}(&self);\n}\n"),
            snippet("rust", "test", "test module",
                    "#[cfg(test)]\nmod tests {\n    use super::*;\n\n    #[test]\n    fn ${1:it_works}() {\n        assert_eq!(${2:1 + 1}, 2);\n    }\n}\n"),
            snippet("rust", "match", "match", "match ${1:value} {\n    ${2:Some(x)} => ${3:x},\n    _ => ${4:todo!()},\n}\n"),
            snippet("rust", "result", "Result function",
                    "fn ${1:run}() -> Result<${2:()}, ${3:Box<dyn std::error::Error>}> {\n    ${4:Ok(())}\n}\n"),
        }));
    out.push_back(manifest(
        "hela.go", "Go Language Support", "Language",
        "Go syntax, gopls language server, go toolchain detection and idiomatic snippets.", 10,
        {language("go", "Go", {".go"}, {}, "go", {"go"},
                  {"gopls", "gofmt", "gofumpt", "golangci-lint", "go"}, {"gopls"})},
        {
            snippet("go", "main", "main package",
                    "package main\n\nimport \"fmt\"\n\nfunc main() {\n    ${1:fmt.Println(\"Hello, Helheim\")}\n}\n"),
            snippet("go", "func", "function", "func ${1:Name}(${2:value string}) ${3:error} {\n    ${4:return nil}\n}\n"),
            snippet("go", "method", "method", "func (r *${1:Receiver}) ${2:Method}() {\n    ${3}\n}\n"),
            snippet("go", "struct", "struct", "type ${1:Name} struct {\n    ${2:Value string}\n}\n"),
            snippet("go", "iferr", "if err != nil", "if err != nil {\n    return ${1:fmt.Errorf(\"${2:failed}: %w\", err)}\n}\n"),
            snippet("go", "http", "http handler",
                    "func ${1:handler}(w http.ResponseWriter, r *http.Request) {\n    ${2:w.Header().Set(\"Content-Type\", \"application/json\")}\n    json.NewEncoder(w).Encode(${3:map[string]string{\"status\": \"ok\"}})\n}\n"),
            snippet("go", "goroutine", "goroutine", "go func() {\n    ${1}\n}()\n"),
        }));

    out.push_back(manifest(
        "hela.dart", "Dart Language Support", "Language",
        "Dart syntax, Dart language server, Dart/Flutter SDK detection and widget snippets.", 10,
        {language("dart", "Dart", {".dart"}, {}, "dart", {"dart", "flutter"},
                  {"flutter", "dart"}, {"dart-language-server"})},
        {
            snippet("dart", "main", "main()", "void main() {\n  ${1:print('Hello, Helheim');}\n}\n"),
            snippet("dart", "class", "class", "class ${1:Name} {\n  final ${2:String} ${3:value};\n\n  const ${1:Name}(this.${3:value});\n}\n"),
            snippet("dart", "stless", "StatelessWidget",
                    "class ${1:MyWidget} extends StatelessWidget {\n  const ${1:MyWidget}({super.key});\n\n  @override\n  Widget build(BuildContext context) {\n    return ${2:const SizedBox.shrink()};\n  }\n}\n"),
            snippet("dart", "stful", "StatefulWidget",
                    "class ${1:MyWidget} extends StatefulWidget {\n  const ${1:MyWidget}({super.key});\n\n  @override\n  State<${1:MyWidget}> createState() => _${1:MyWidget}State();\n}\n\nclass _${1:MyWidget}State extends State<${1:MyWidget}> {\n  @override\n  Widget build(BuildContext context) {\n    return ${2:const SizedBox.shrink()};\n  }\n}\n"),
            snippet("dart", "test", "widget test",
                    "testWidgets('${1:pumps widget}', (tester) async {\n  await tester.pumpWidget(const ${2:MyApp}());\n  expect(find.text('${3:Hello}'), findsOneWidget);\n});\n"),
        }));
    out.push_back(manifest(
        "hela.elixir", "Elixir Language Support", "Language",
        "Elixir syntax, ElixirLS language server, Elixir/Mix detection and OTP snippets.", 10,
        {language("elixir", "Elixir", {".ex", ".exs"}, {}, "elixir", {"elixir", "elixirc", "mix"},
                  {"mix", "elixir"}, {"elixir-ls"})},
        {
            snippet("elixir", "defmodule", "defmodule",
                    "defmodule ${1:MyApp.Name} do\n  @moduledoc \"\"\"\n  ${2:Description}\n  \"\"\"\n\n  ${3}\nend\n"),
            snippet("elixir", "def", "def", "def ${1:name}(${2:args}) do\n  ${3}\nend\n"),
            snippet("elixir", "defp", "defp", "defp ${1:name}(${2:args}) do\n  ${3}\nend\n"),
            snippet("elixir", "test", "ExUnit test", "test \"${1:description}\" do\n  assert ${2:true}\nend\n"),
            snippet("elixir", "pipe", "pipe chain", "${1:value}\n|> ${2:transform()}\n|> ${3:IO.inspect()}\n"),
            snippet("elixir", "genserver", "GenServer",
                    "defmodule ${1:MyApp.Worker} do\n  use GenServer\n\n  def start_link(opts), do: GenServer.start_link(__MODULE__, opts, name: __MODULE__)\n\n  @impl true\n  def init(state), do: {:ok, state}\n\n  @impl true\n  def handle_call(:ping, _from, state), do: {:reply, :pong, state}\nend\n"),
            snippet("elixir", "case", "case", "case ${1:value} do\n  ${2::ok} -> ${3}\n  _ -> ${4}\nend\n"),
        }));

    out.push_back(manifest(
        "hela.kotlin", "Kotlin Language Support", "Language",
        "Kotlin syntax, Kotlin Language Server, kotlinc/Gradle detection and coroutine snippets.", 10,
        {language("kotlin", "Kotlin", {".kt", ".kts"}, {}, "kotlin", {"kotlinc", "java"},
                  {"gradle", "ktlint"}, {"kotlin-language-server"})},
        {
            snippet("kotlin", "main", "main()", "fun main() {\n    ${1:println(\"Hello, Helheim\")}\n}\n"),
            snippet("kotlin", "class", "class", "class ${1:Name}(val ${2:value}: String) {\n    ${3}\n}\n"),
            snippet("kotlin", "dataclass", "data class", "data class ${1:Name}(val ${2:id}: Long, val ${3:name}: String)\n"),
            snippet("kotlin", "fun", "function", "fun ${1:name}(${2:value: String}): ${3:Unit} {\n    ${4}\n}\n"),
            snippet("kotlin", "suspend", "suspend function",
                    "suspend fun ${1:name}(): ${2:Unit} = coroutineScope {\n    ${3}\n}\n"),
            snippet("kotlin", "when", "when expression",
                    "val result = when (${1:value}) {\n    ${2:is String} -> ${3:value}\n    else -> ${4:null}\n}\n"),
            snippet("kotlin", "ext", "extension function",
                    "fun String.${1:toTitle}(): String = ${2:this.trim()}\n"),
        }));
    out.push_back(manifest(
        "hela.swift", "Swift Language Support", "Language",
        "Swift syntax, SourceKit-LSP, Swift toolchain detection and SwiftUI-ready snippets.", 10,
        {language("swift", "Swift", {".swift"}, {}, "swift", {"swiftc", "swift"},
                  {"swiftformat", "swiftlint"}, {"sourcekit-lsp"})},
        {
            snippet("swift", "struct", "struct", "struct ${1:Name} {\n    let ${2:value}: String\n}\n"),
            snippet("swift", "class", "class", "final class ${1:Name} {\n    init(${2:value}: String) {\n        self.${2:value} = ${2:value}\n    }\n}\n"),
            snippet("swift", "func", "function", "func ${1:name}(${2:value: String}) -> ${3:Void} {\n    ${4}\n}\n"),
            snippet("swift", "guard", "guard let", "guard let ${1:value} = ${2:optional} else {\n    ${3:return}\n}\n"),
            snippet("swift", "view", "SwiftUI View",
                    "struct ${1:ContentView}: View {\n    var body: some View {\n        ${2:Text(\"Hello, Helheim\")}\n    }\n}\n"),
        }));

    out.push_back(manifest(
        "hela.ruby", "Ruby Language Support", "Language",
        "Ruby syntax, Solargraph/Ruby LSP, Bundler detection and Rails-ready snippets.", 10,
        {language("ruby", "Ruby", {".rb", ".rake", ".gemspec", ".ru"},
                  {"rakefile", "gemfile", "guardfile"}, "ruby", {"ruby", "bundle"},
                  {"gem", "bundle", "rubocop", "rails"}, {"solargraph", "ruby-lsp"})},
        {
            snippet("ruby", "class", "class", "class ${1:Name}\n  def initialize(${2:value})\n    @${2:value} = ${2:value}\n  end\n\n  ${3}\nend\n"),
            snippet("ruby", "def", "method", "def ${1:name}(${2:args})\n  ${3}\nend\n"),
            snippet("ruby", "module", "module", "module ${1:Name}\n  ${2}\nend\n"),
            snippet("ruby", "block", "block", "${1:items}.each do |${2:item}|\n  ${3}\nend\n"),
            snippet("ruby", "test", "Minitest test", "def test_${1:name}\n  assert_equal ${2:expected}, ${3:actual}\nend\n"),
        }));

    out.push_back(manifest(
        "hela.php", "PHP Language Support", "Language",
        "PHP syntax, Phpactor/Intelephense language servers, Composer detection and snippets.", 10,
        {language("php", "PHP", {".php", ".phtml", ".php3", ".php4", ".php5"}, {}, "php", {"php"},
                  {"composer", "phpstan", "phpcs", "phpunit"}, {"phpactor", "intelephense"})},
        {
            snippet("php", "class", "class", "<?php\n\nnamespace ${1:App};\n\nclass ${2:Name}\n{\n    ${3}\n}\n"),
            snippet("php", "function", "function", "function ${1:name}(${2:string $value}): ${3:void}\n{\n    ${4}\n}\n"),
            snippet("php", "route", "symfony route", "#[Route('/${1:path}', name: '${2:name}')]\npublic function ${3:index}(): Response\n{\n    return $this->render('${4:template}.html.twig');\n}\n"),
            snippet("php", "try", "try/catch", "try {\n    ${1}\n} catch (\\${2:Throwable} $exception) {\n    ${3:logger()->error($exception->getMessage());}\n}\n"),
            snippet("php", "foreach", "foreach", "foreach (${1:$items} as ${2:$key} => ${3:$value}) {\n    ${4}\n}\n"),
        }));

    out.push_back(manifest(
        "hela.erlang", "Erlang Language Support", "Language",
        "Erlang syntax, erlang_ls detection, OTP behaviours and module snippets.", 10,
        {language("erlang", "Erlang", {".erl", ".hrl"}, {}, "erlang", {"erl", "erlc"},
                  {"erl"}, {"erlang_ls"})},
        {
            snippet("erlang", "module", "module", "-module(${1:name}).\n-export([${2:start/0}]).\n\n${3}\n"),
            snippet("erlang", "fun", "function", "${1:name}(${2:Args}) ->\n    ${3:ok}.\n"),
            snippet("erlang", "gen_server", "gen_server",
                    "-behaviour(gen_server).\n-export([start_link/0, init/1, handle_call/3]).\n\nstart_link() -> gen_server:start_link({local, ?MODULE}, ?MODULE, [], []).\ninit([]) -> {ok, #{}}.\nhandle_call(_Request, _From, State) -> {reply, ok, State}.\n"),
        }));
    out.push_back(manifest(
        "hela.scala", "Scala Language Support", "Language",
        "Scala syntax, sbt/scala-cli detection and functional snippets.", 10,
        {language("scala", "Scala", {".scala", ".sc"}, {}, "scala", {"scalac", "scala-cli", "sbt"},
                  {"sbt", "scala-cli", "java"})},
        {
            snippet("scala", "object", "object", "object ${1:Main} {\n  def main(args: Array[String]): Unit = {\n    ${2:println(\"Hello, Helheim\")}\n  }\n}\n"),
            snippet("scala", "def", "def", "def ${1:name}(${2:value: String}): ${3:Unit} = {\n  ${4}\n}\n"),
            snippet("scala", "caseclass", "case class", "final case class ${1:Name}(${2:value: String})\n"),
            snippet("scala", "trait", "trait", "trait ${1:Name} {\n  def ${2:run}(): Unit\n}\n"),
        }));

    out.push_back(manifest(
        "hela.fsharp", "F# Language Support", "Language",
        "F# syntax, F# Autocomplete language server and .NET SDK support.", 10,
        {language("fsharp", "F#", {".fs", ".fsi", ".fsx"}, {}, "fsharp", {"dotnet"},
                  {"dotnet"}, {"fsautocomplete"})},
        {
            snippet("fsharp", "module", "module", "module ${1:Name}\n\n${2}\n"),
            snippet("fsharp", "let", "let binding", "let ${1:name} ${2:value} = ${3:value}\n"),
            snippet("fsharp", "func", "function", "let ${1:add} ${2:x} ${3:y} = ${4:x + y}\n"),
            snippet("fsharp", "record", "record type", "type ${1:Name} = { ${2:Value: string} }\n"),
            snippet("fsharp", "match", "match", "match ${1:value} with\n| ${2:Some x} -> ${3:x}\n| None -> ${4:0}\n"),
        }));

    out.push_back(manifest(
        "hela.vb", "Visual Basic .NET Support", "Language",
        "Visual Basic syntax, .NET SDK toolchain detection and VB snippets.", 10,
        {language("vb", "Visual Basic", {".vb"}, {}, "vb", {"dotnet"}, {"dotnet"})},
        {
            snippet("vb", "module", "module", "Module ${1:Program}\n    Sub Main()\n        ${2:Console.WriteLine(\"Hello, Helheim\")}\n    End Sub\nEnd Module\n"),
            snippet("vb", "sub", "Sub", "Private Sub ${1:Name}()\n    ${2}\nEnd Sub\n"),
            snippet("vb", "function", "Function", "Private Function ${1:Name}() As ${2:String}\n    Return ${3:\"\"}\nEnd Function\n"),
        }));

    out.push_back(manifest(
        "hela.objectivec", "Objective-C Language Support", "Language",
        "Objective-C syntax, clangd language server and C/Clang toolchain detection.", 10,
        {language("objectivec", "Objective-C", {".m", ".mm"}, {}, "objectivec", {"clang", "cl"},
                  {"clang-format"}, {"clangd"})},
        {
            snippet("objectivec", "interface", "@interface",
                    "@interface ${1:Name} : ${2:NSObject}\n\n@property (nonatomic, copy) NSString *${3:value};\n\n@end\n"),
            snippet("objectivec", "implementation", "@implementation",
                    "@implementation ${1:Name}\n\n- (instancetype)init {\n    self = [super init];\n    if (self) {\n        ${2}\n    }\n    return self;\n}\n\n@end\n"),
            snippet("objectivec", "method", "method", "- (${1:void})${2:name}(${3:NSString *}value) {\n    ${4}\n}\n"),
        }));
    out.push_back(manifest(
        "hela.lua", "Lua Language Support", "Language",
        "Lua syntax, lua-language-server, luacheck/StyLua tooling and Neovim-friendly snippets.", 10,
        {language("lua", "Lua", {".lua"}, {}, "lua", {"lua", "luac"},
                  {"luacheck", "stylua", "lua"}, {"lua-language-server"})},
        {
            snippet("lua", "func", "function", "local function ${1:name}(${2:args})\n    ${3}\nend\n"),
            snippet("lua", "module", "module table", "local M = {}\n\nfunction M.${1:setup}(opts)\n    ${2}\nend\n\nreturn M\n"),
            snippet("lua", "for", "generic for", "for ${1:key}, ${2:value} in pairs(${3:tbl}) do\n    ${4}\nend\n"),
            snippet("lua", "autocmd", "Neovim autocmd",
                    "vim.api.nvim_create_autocmd(\"${1:BufWritePre}\", {\n    group = ${2:group},\n    callback = function(args)\n        ${3}\n    end,\n})\n"),
        }));

    out.push_back(manifest(
        "hela.r", "R Language Support", "Language",
        "R syntax, Rscript detection, languageserver and tidyverse snippets.", 10,
        {language("r", "R", {".r", ".rmd", ".rscript"}, {}, "r", {"Rscript"}, {"Rscript"})},
        {
            snippet("r", "func", "function", "${1:name} <- function(${2:x}) {\n  ${3}\n}\n"),
            snippet("r", "library", "library", "library(${1:ggplot2})\n"),
            snippet("r", "tibble", "tibble", "${1:data} <- tibble::tibble(\n  ${2:id} = ${3:1:10}\n)\n"),
            snippet("r", "ggplot", "ggplot", "ggplot(${1:data}, aes(x = ${2:x}, y = ${3:y})) +\n  geom_${4:point}() +\n  theme_minimal()\n"),
        }));

    out.push_back(manifest(
        "hela.julia", "Julia Language Support", "Language",
        "Julia syntax, Julia runtime detection and scientific computing snippets.", 10,
        {language("julia", "Julia", {".jl"}, {}, "julia", {"julia"}, {"julia"})},
        {
            snippet("julia", "func", "function", "function ${1:name}(${2:x})\n    ${3:return x}\nend\n"),
            snippet("julia", "struct", "struct", "struct ${1:Name}\n    ${2:value::Float64}\nend\n"),
            snippet("julia", "module", "module", "module ${1:Name}\n\n${2}\n\nend\n"),
            snippet("julia", "let", "let block", "let ${1:x} = ${2:1}\n    ${3}\nend\n"),
        }));

    out.push_back(manifest(
        "hela.haskell", "Haskell Language Support", "Language",
        "Haskell syntax, GHC/Cabal/Stack detection and Haskell Language Server support.", 10,
        {language("haskell", "Haskell", {".hs", ".lhs"}, {}, "haskell", {"ghc", "cabal", "stack"},
                  {"cabal", "stack"}, {"haskell-language-server-wrapper"})},
        {
            snippet("haskell", "main", "main", "module Main where\n\nmain :: IO ()\nmain = ${1:putStrLn \"Hello, Helheim\"}\n"),
            snippet("haskell", "module", "module", "module ${1:Name} where\n\n${2}\n"),
            snippet("haskell", "func", "function", "${1:name} :: ${2:Int} -> ${3:Int}\n${1:name} x = ${4:x}\n"),
            snippet("haskell", "data", "data type", "data ${1:Name} = ${2:Constructor} ${3:Int}\n"),
        }));

    out.push_back(manifest(
        "hela.clojure", "Clojure Language Support", "Language",
        "Clojure/ClojureScript syntax, clojure-lsp and Leiningen/deps tooling.", 10,
        {language("clojure", "Clojure", {".clj", ".cljs", ".cljc", ".edn"}, {}, "clojure",
                  {"clojure"}, {"lein", "clojure"}, {"clojure-lsp"})},
        {
            snippet("clojure", "ns", "namespace", "(ns ${1:my-app.core}\n  (:require [${2:clojure.string :as str}]))\n"),
            snippet("clojure", "defn", "defn", "(defn ${1:name}\n  \"${2:Docstring}\"\n  [${3:args}]\n  ${4})\n"),
            snippet("clojure", "let", "let", "(let [${1:x} ${2:1}]\n  ${3})\n"),
            snippet("clojure", "test", "deftest", "(deftest ${1:test-name}\n  (is (= ${2:expected} ${3:actual})))\n"),
        }));

    out.push_back(manifest(
        "hela.ocaml", "OCaml Language Support", "Language",
        "OCaml syntax, ocaml-lsp, dune/opam detection and functional snippets.", 10,
        {language("ocaml", "OCaml", {".ml", ".mli"}, {}, "ocaml", {"ocamlc", "dune", "opam"},
                  {"dune", "opam"}, {"ocamllsp"})},
        {
            snippet("ocaml", "let", "let binding", "let ${1:name} = ${2:value}\n"),
            snippet("ocaml", "func", "function", "let ${1:name} ${2:x} = ${3:x}\n"),
            snippet("ocaml", "module", "module", "module ${1:Name} = struct\n  ${2}\nend\n"),
            snippet("ocaml", "match", "match", "match ${1:value} with\n| ${2:Some x} -> ${3:x}\n| None -> ${4:0}\n"),
        }));
    out.push_back(manifest(
        "hela.perl", "Perl Language Support", "Language",
        "Perl syntax, Perl Navigator LSP detection and modern Perl snippets.", 10,
        {language("perl", "Perl", {".pl", ".pm", ".t"}, {}, "perl", {"perl"}, {"perl"},
                  {"perlnavigator"})},
        {
            snippet("perl", "package", "package", "package ${1:Name};\nuse strict;\nuse warnings;\n\n${2}\n1;\n"),
            snippet("perl", "sub", "subroutine", "sub ${1:name} {\n    my (${2:$value}) = @_;\n    ${3:return $value;}\n}\n"),
            snippet("perl", "use", "use module", "use ${1:Data::Dumper};${0}\n"),
        }));

    out.push_back(manifest(
        "hela.zig", "Zig Language Support", "Language",
        "Zig syntax, ZLS language server, zig compiler detection and allocator snippets.", 10,
        {language("zig", "Zig", {".zig", ".zon"}, {}, "zig", {"zig"}, {"zig"}, {"zls"})},
        {
            snippet("zig", "main", "main()", "const std = @import(\"std\");\n\npub fn main() !void {\n    ${1:std.debug.print(\"Hello, Helheim\\n\", .{});}\n}\n"),
            snippet("zig", "fn", "function", "fn ${1:name}(${2:value: u32}) ${3:void} {\n    ${4}\n}\n"),
            snippet("zig", "struct", "struct", "const ${1:Name} = struct {\n    ${2:value: u32},\n};\n"),
            snippet("zig", "test", "test", "test \"${1:expected behavior}\" {\n    try std.testing.expectEqual(${2:1}, ${3:1});\n}\n"),
        }));

    out.push_back(manifest(
        "hela.nim", "Nim Language Support", "Language",
        "Nim syntax, Nim LSP, nimble tooling and proc snippets.", 10,
        {language("nim", "Nim", {".nim", ".nims", ".nimble"}, {}, "nim", {"nim"},
                  {"nimble"}, {"nimlsp"})},
        {
            snippet("nim", "proc", "proc", "proc ${1:name}(${2:x: int}): ${3:int} =\n  ${4:x}\n"),
            snippet("nim", "main", "main", "when isMainModule:\n  ${1:echo \"Hello, Helheim\"}\n"),
            snippet("nim", "type", "object type", "type\n  ${1:Name}* = object\n    ${2:value*: string}\n"),
        }));

    out.push_back(manifest(
        "hela.crystal", "Crystal Language Support", "Language",
        "Crystal syntax, crystal compiler detection and Ruby-like snippets.", 10,
        {language("crystal", "Crystal", {".cr"}, {}, "crystal", {"crystal"}, {"crystal"})},
        {
            snippet("crystal", "def", "method", "def ${1:name}(${2:value} : String) : ${3:Nil}\n  ${4}\nend\n"),
            snippet("crystal", "class", "class", "class ${1:Name}\n  property ${2:value} : String\n\n  def initialize(@${2:value} : String)\n  end\nend\n"),
            snippet("crystal", "spec", "spec", "require \"spec\"\n\ndescribe ${1:Name} do\n  it \"${2:works}\" do\n    ${3:expect(true).to be_true}\n  end\nend\n"),
        }));

    out.push_back(manifest(
        "hela.pascal", "Pascal / Delphi Support", "Language",
        "Object Pascal syntax, Free Pascal compiler detection and unit snippets.", 10,
        {language("pascal", "Pascal", {".pas", ".pp", ".dpr"}, {}, "pascal", {"fpc"}, {"fpc"})},
        {
            snippet("pascal", "program", "program", "program ${1:Name};\nbegin\n  ${2:WriteLn('Hello, Helheim');}\nend.\n"),
            snippet("pascal", "unit", "unit", "unit ${1:Name};\n\ninterface\n\n${2}\n\nimplementation\n\nend.\n"),
        }));
    out.push_back(manifest(
        "hela.fortran", "Fortran Language Support", "Language",
        "Modern Fortran syntax, GNU Fortran detection and scientific snippets.", 10,
        {language("fortran", "Fortran", {".f90", ".f95", ".f03", ".f08", ".f", ".for", ".f77"},
                  {}, "fortran", {"gfortran"}, {"gfortran"})},
        {
            snippet("fortran", "program", "program", "program ${1:main}\n  implicit none\n  ${2:print *, \"Hello, Helheim\"}\nend program ${1:main}\n"),
            snippet("fortran", "subroutine", "subroutine", "subroutine ${1:name}(${2:x})\n  ${3}\nend subroutine ${1:name}\n"),
            snippet("fortran", "module", "module", "module ${1:Name}\n  implicit none\n  ${2}\nend module ${1:Name}\n"),
        }));

    out.push_back(manifest(
        "hela.cobol", "COBOL Language Support", "Language",
        "COBOL syntax, GnuCOBOL detection and fixed-format snippets.", 10,
        {language("cobol", "COBOL", {".cob", ".cbl", ".cpy"}, {}, "cobol", {"cobc"}, {"cobc"})},
        {
            snippet("cobol", "program", "program",
                    "       IDENTIFICATION DIVISION.\n       PROGRAM-ID. ${1:HELLO}.\n       PROCEDURE DIVISION.\n           DISPLAY \"Hello, Helheim\".\n           STOP RUN.\n"),
        }));

    out.push_back(manifest(
        "hela.assembly", "Assembly Language Support", "Language",
        "x86-64 assembly syntax, NASM detection and system-call snippets.", 10,
        {language("assembly", "Assembly", {".asm", ".nasm", ".s"}, {}, "assembly", {"nasm", "gcc"},
                  {"nasm"})},
        {
            snippet("asm", "global", "global _start", "global _start\n\nsection .text\n_start:\n    ${1:mov rax, 60}\n    ${2:mov rdi, 0}\n    syscall\n"),
            snippet("asm", "section", "data section", "section .data\n${1:message: db \"Hello, Helheim\", 10}\nmessage_len: equ $ - message\n"),
        }));

    out.push_back(manifest(
        "hela.groovy", "Groovy Language Support", "Language",
        "Groovy/Gradle DSL syntax, Groovy runtime detection and Jenkins-ready snippets.", 10,
        {language("groovy", "Groovy", {".groovy", ".gradle"}, {}, "groovy", {"groovy", "java"},
                  {"gradle"}, {})},
        {
            snippet("groovy", "class", "class", "class ${1:Name} {\n    ${2}\n}\n"),
            snippet("groovy", "def", "method", "def ${1:name}(${2:args}) {\n    ${3}\n}\n"),
            snippet("groovy", "pipeline", "Jenkins pipeline",
                    "pipeline {\n    agent any\n    stages {\n        stage('${1:Build}') {\n            steps {\n                ${2:sh './gradlew build'}\n            }\n        }\n    }\n}\n"),
        }));

    out.push_back(manifest(
        "hela.powershell", "PowerShell Language Support", "Language",
        "PowerShell syntax, pwsh detection and script snippets.", 10,
        {language("powershell", "PowerShell", {".ps1", ".psm1", ".psd1"}, {}, "powershell",
                  {"pwsh"}, {"pwsh"})},
        {
            snippet("powershell", "function", "function",
                    "function ${1:Name} {\n    [CmdletBinding()]\n    param(\n        [Parameter(Mandatory)] [string]$${2:Value}\n    )\n    ${3}\n}\n"),
            snippet("powershell", "foreach", "foreach", "foreach ($${1:item} in $${2:items}) {\n    ${3}\n}\n"),
            snippet("powershell", "try", "try/catch", "try {\n    ${1}\n} catch {\n    Write-Error $_\n}\n"),
        }));

    out.push_back(manifest(
        "hela.batch", "Batch Script Support", "Language",
        "Windows batch syntax and command script snippets.", 10,
        {language("batch", "Batch", {".bat", ".cmd"}, {}, "batch", {}, {})},
        {
            snippet("batch", "echo", "echo off", "@echo off\nsetlocal\n${1:echo Hello, Helheim}\nendlocal\n"),
            snippet("batch", "if", "if block", "if ${1:exist \"${2:path}\"} (\n    ${3:echo found}\n)\n"),
        }));
    out.push_back(manifest(
        "hela.sql", "SQL Language Support", "Language",
        "SQL syntax, sqls language server and PostgreSQL/MySQL/SQLite snippets.", 10,
        {language("sql", "SQL", {".sql", ".ddl", ".dml"}, {}, "sql", {}, {"sqlite3", "psql", "mysql"},
                  {"sqls"})},
        {
            snippet("sql", "select", "SELECT", "SELECT ${1:column}\nFROM ${2:table}\nWHERE ${3:condition}\nORDER BY ${4:column};\n"),
            snippet("sql", "table", "CREATE TABLE",
                    "CREATE TABLE ${1:name} (\n    id ${2:BIGINT} PRIMARY KEY,\n    ${3:created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP}\n);\n"),
            snippet("sql", "insert", "INSERT", "INSERT INTO ${1:table} (${2:columns})\nVALUES (${3:values})\nRETURNING id;\n"),
            snippet("sql", "join", "JOIN", "SELECT a.*, b.*\nFROM ${1:table_a} a\nJOIN ${2:table_b} b ON b.${3:id} = a.${4:id};\n"),
        }));

    out.push_back(manifest(
        "hela.shell", "Shell Script Support", "Language",
        "Bash/Zsh syntax, shellcheck/shfmt, Bash Language Server and scripting snippets.", 10,
        {language("shell", "Shell Script", {".sh", ".bash", ".zsh"}, {".bashrc", ".zshrc", ".profile"},
                  "shell", {"bash"}, {"shellcheck", "shfmt"}, {"bash-language-server"})},
        {
            snippet("shell", "shebang", "bash shebang", "#!/usr/bin/env bash\nset -euo pipefail\n\n${1}\n"),
            snippet("shell", "func", "function", "${1:name}() {\n    local ${2:value}=\"$${3:1}\"\n    ${4}\n}\n"),
            snippet("shell", "if", "if statement", "if [[ ${1:-d \"\\$1\"} ]]; then\n    ${2}\nfi\n"),
            snippet("shell", "for", "for loop", "for ${1:item} in ${2:\"$@\"}; do\n    ${3:echo \"$item\"}\ndone\n"),
            snippet("shell", "case", "case", "case \"${1:\\$1}\" in\n    ${2:start})\n        ${3}\n        ;;\n    *)\n        ;;\nesac\n"),
        }));

    out.push_back(manifest(
        "hela.html", "HTML Language Support", "Language",
        "HTML5 syntax, HTML Language Server and semantic markup snippets.", 10,
        {language("html", "HTML", {".html", ".htm", ".xhtml", ".hbs", ".handlebars"},
                  {}, "html", {}, {"vscode-html-language-server"}, {"vscode-html-language-server"})},
        {
            snippet("html", "html5", "HTML5 document",
                    "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n    <meta charset=\"UTF-8\">\n    <meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\">\n    <title>${1:Document}</title>\n</head>\n<body>\n    ${2}\n</body>\n</html>\n"),
            snippet("html", "div", "div", "<div class=\"${1:class}\">${2}</div>"),
            snippet("html", "a", "link", "<a href=\"${1:url}\">${2:text}</a>"),
            snippet("html", "img", "image", "<img src=\"${1:src}\" alt=\"${2:description}\">"),
            snippet("html", "form", "form", "<form action=\"${1:/submit}\" method=\"${2:post}\">\n    ${3}\n    <button type=\"submit\">${4:Submit}</button>\n</form>\n"),
        }));

    out.push_back(manifest(
        "hela.css", "CSS / SCSS / Less Support", "Language",
        "CSS, SCSS, Sass and Less syntax, CSS Language Server and Stylelint integration.", 10,
        {language("css", "CSS", {".css", ".scss", ".sass", ".less"}, {}, "css", {},
                  {"stylelint"}, {"vscode-css-language-server"})},
        {
            snippet("css", "flex", "flex container", "display: flex;\njustify-content: ${1:center};\nalign-items: ${2:center};\ngap: ${3:1rem};\n"),
            snippet("css", "grid", "grid container", "display: grid;\ngrid-template-columns: repeat(${1:3}, minmax(0, 1fr));\ngap: ${2:1rem};\n"),
            snippet("css", "media", "@media query", "@media (min-width: ${1:768px}) {\n    ${2}\n}\n"),
            snippet("css", "keyframes", "@keyframes", "@keyframes ${1:fade} {\n    from { opacity: 0; }\n    to { opacity: 1; }\n}\n"),
            snippet("css", "vars", ":root variables", ":root {\n    --${1:color-bg}: ${2:#070B12};\n    --${3:color-text}: ${4:#DCE7F5};\n}\n"),
        }));
    out.push_back(manifest(
        "hela.json", "JSON Support", "Data",
        "JSON/JSONC syntax, JSON Language Server and package/config snippets.", 10,
        {language("json", "JSON", {".json", ".jsonc", ".json5"}, {}, "json", {},
                  {"vscode-json-language-server"}, {"vscode-json-language-server"})},
        {
            snippet("json", "package", "package.json",
                    "{\n  \"name\": \"${1:app}\",\n  \"version\": \"${2:0.1.0}\",\n  \"type\": \"module\",\n  \"scripts\": {\n    \"dev\": \"${3:vite}\",\n    \"build\": \"${4:vite build}\"\n  }\n}\n"),
        }));

    out.push_back(manifest(
        "hela.yaml", "YAML Support", "Data",
        "YAML syntax, YAML Language Server and CI/compose snippets.", 10,
        {language("yaml", "YAML", {".yml", ".yaml"}, {}, "yaml", {}, {"yamllint"},
                  {"yaml-language-server"})},
        {
            snippet("yaml", "dockercompose", "docker-compose service",
                    "services:\n  ${1:app}:\n    image: ${2:node:20-alpine}\n    ports:\n      - \"${3:3000}:${3:3000}\"\n    environment:\n      - ${4:NODE_ENV=production}\n"),
        }));

    out.push_back(manifest(
        "hela.toml", "TOML Support", "Data",
        "TOML syntax, Taplo language server and Cargo/pyproject snippets.", 10,
        {language("toml", "TOML", {".toml"}, {}, "toml", {}, {"taplo"}, {"taplo"})},
        {
            snippet("toml", "package", "Cargo package",
                    "[package]\nname = \"${1:app}\"\nversion = \"${2:0.1.0}\"\nedition = \"${3:2021}\"\n\n[dependencies]\n${4}\n"),
        }));

    out.push_back(manifest(
        "hela.xml", "XML Support", "Data",
        "XML/XSD/XSLT/SVG syntax and structured document snippets.", 10,
        {language("xml", "XML", {".xml", ".xsd", ".xsl", ".xslt", ".svg", ".plist"}, {}, "xml", {}, {})},
        {
            snippet("xml", "pom", "Maven pom.xml",
                    "<project xmlns=\"http://maven.apache.org/POM/4.0.0\">\n    <modelVersion>4.0.0</modelVersion>\n    <groupId>${1:com.example}</groupId>\n    <artifactId>${2:app}</artifactId>\n    <version>${3:1.0-SNAPSHOT}</version>\n</project>\n"),
        }));

    out.push_back(manifest(
        "hela.markdown", "Markdown Support", "Data",
        "Markdown syntax, Marksman language server, markdownlint and documentation snippets.", 10,
        {language("markdown", "Markdown", {".md", ".markdown", ".mdx"}, {}, "markdown", {},
                  {"markdownlint"}, {"marksman"})},
        {
            snippet("markdown", "h1", "heading", "# ${1:Title}\n"),
            snippet("markdown", "code", "fenced code", "```${1:language}\n${2:code}\n```\n"),
            snippet("markdown", "table", "table", "| ${1:Column} | ${2:Value} |\n| --- | --- |\n| ${3:a} | ${4:b} |\n"),
            snippet("markdown", "link", "link", "[${1:text}](${2:url})"),
        }));

    out.push_back(manifest(
        "hela.docker", "Docker & Compose Support", "DevOps",
        "Dockerfile/Compose syntax, Docker LS, Hadolint and container snippets.", 10,
        {language("docker", "Dockerfile", {".dockerfile"}, {"dockerfile", "containerfile"}, "docker",
                  {}, {"docker", "hadolint"}, {"docker-langserver"})},
        {
            snippet("docker", "from", "multi-stage Dockerfile",
                    "FROM ${1:node:20-alpine} AS build\nWORKDIR /app\nCOPY package*.json ./\nRUN npm ci\nCOPY . .\nRUN npm run build\n\nFROM ${2:nginx:alpine}\nCOPY --from=build /app/dist /usr/share/nginx/html\nEXPOSE ${3:80}\nCMD [\"nginx\", \"-g\", \"daemon off;\"]\n"),
            snippet("docker", "node", "Node.js Dockerfile",
                    "FROM ${1:node:20-alpine}\nWORKDIR /app\nENV NODE_ENV=production\nCOPY package*.json ./\nRUN npm ci --omit=dev\nCOPY . .\nEXPOSE ${2:3000}\nCMD [\"node\", \"${3:dist/index.js}\"]\n"),
            snippet("docker", "python", "Python Dockerfile",
                    "FROM ${1:python:3.12-slim}\nWORKDIR /app\nENV PYTHONDONTWRITEBYTECODE=1 PYTHONUNBUFFERED=1\nCOPY requirements.txt .\nRUN pip install --no-cache-dir -r requirements.txt\nCOPY . .\nEXPOSE ${2:8000}\nCMD [\"${3:python}\", \"-m\", \"${4:app}\"]\n"),
        }));

    out.push_back(manifest(
        "hela.makefile", "Makefile Support", "Build",
        "GNU Make syntax and build target snippets.", 10,
        {language("makefile", "Makefile", {".mk", ".mak"}, {"makefile", "gnumakefile"}, "makefile",
                  {}, {"make"})},
        {
            snippet("makefile", "target", "target", ".PHONY: ${1:all}\n${1:all}: ${2:deps}\n\t${3:@echo done}\n"),
            snippet("makefile", "vars", "variables", "CC := ${1:gcc}\nCFLAGS := ${2:-Wall -Wextra -O2}\n"),
        }));

    out.push_back(manifest(
        "hela.cmake", "CMake Support", "Build",
        "CMake syntax, CMake Language Server, Ninja/Make detection and CMake snippets.", 10,
        {language("cmake", "CMake", {".cmake"}, {"cmakelists.txt"}, "cmake", {"cmake"},
                  {"ninja", "make", "ctest"}, {"cmake-language-server"})},
        {
            snippet("cmake", "project", "project",
                    "cmake_minimum_required(VERSION ${1:3.24})\nproject(${2:app} LANGUAGES CXX)\n\nset(CMAKE_CXX_STANDARD ${3:20})\nset(CMAKE_CXX_STANDARD_REQUIRED ON)\n\n${4}\n"),
            snippet("cmake", "exe", "add_executable",
                    "add_executable(${1:app} ${2:main.cpp})\ntarget_link_libraries(${1:app} PRIVATE ${3:libs})\n"),
            snippet("cmake", "lib", "add_library",
                    "add_library(${1:lib} STATIC ${2:src/lib.cpp})\ntarget_include_directories(${1:lib} PUBLIC ${3:include})\n"),
            snippet("cmake", "find", "find_package",
                    "find_package(${1:Threads} REQUIRED)\ntarget_link_libraries(${2:app} PRIVATE ${1:Threads}::${1:Threads})\n"),
        }));
    out.push_back(manifest(
        "hela.terraform", "Terraform / HCL Support", "DevOps",
        "HCL/Terraform syntax, Terraform LS, TFLint and infrastructure snippets.", 10,
        {language("terraform", "Terraform", {".tf", ".tfvars", ".hcl"}, {}, "terraform",
                  {"terraform", "tofu"}, {"tflint"}, {"terraform-ls"})},
        {
            snippet("terraform", "resource", "resource",
                    "resource \"${1:aws_s3_bucket}\" \"${2:main}\" {\n  ${3:bucket = \"my-bucket\"}\n}\n"),
            snippet("terraform", "variable", "variable",
                    "variable \"${1:region}\" {\n  type    = string\n  default = \"${2:us-east-1}\"\n}\n"),
            snippet("terraform", "output", "output",
                    "output \"${1:endpoint}\" {\n  value = ${2:aws_s3_bucket.main.bucket_regional_domain_name}\n}\n"),
            snippet("terraform", "module", "module",
                    "module \"${1:network}\" {\n  source = \"${2:./modules/network}\"\n  cidr   = var.${3:cidr}\n}\n"),
        }));

    out.push_back(manifest(
        "hela.graphql", "GraphQL Support", "Backend",
        "GraphQL schema/query syntax, GraphQL Language Server and operation snippets.", 10,
        {language("graphql", "GraphQL", {".graphql", ".gql"}, {}, "graphql", {}, {},
                  {"graphql-lsp"})},
        {
            snippet("graphql", "query", "query",
                    "query ${1:GetItems}(${2:first: Int = 10}) {\n  ${3:items(first: $2)} {\n    id\n    ${4:name}\n  }\n}\n"),
            snippet("graphql", "mutation", "mutation",
                    "mutation ${1:CreateItem}(${2:input: ItemInput!}) {\n  createItem(input: $2) {\n    id\n  }\n}\n"),
            snippet("graphql", "type", "type",
                    "type ${1:Item} {\n  id: ID!\n  ${2:name: String!}\n}\n"),
            snippet("graphql", "schema", "schema",
                    "type Query {\n  ${1:items}: [${2:Item!}]!\n}\n\ntype ${2:Item} {\n  id: ID!\n}\n"),
        }));

    out.push_back(manifest(
        "hela.protobuf", "Protocol Buffers Support", "Backend",
        "Protobuf syntax, buf/protoc detection and RPC message snippets.", 10,
        {language("protobuf", "Protocol Buffers", {".proto"}, {}, "protobuf", {}, {"buf", "protoc"})},
        {
            snippet("protobuf", "syntax", "proto3 header", "syntax = \"proto3\";\n\npackage ${1:example.v1};\n\n${2}\n"),
            snippet("protobuf", "message", "message",
                    "message ${1:Item} {\n  string id = 1;\n  ${2:string name = 2;}\n}\n"),
            snippet("protobuf", "service", "service",
                    "service ${1:ItemService} {\n  rpc ${2:GetItem}(${3:GetItemRequest}) returns (${4:Item});\n}\n"),
        }));

    out.push_back(manifest(
        "hela.solidity", "Solidity Support", "Language",
        "Solidity syntax, solc/Foundry detection, Solidity Language Server and contract snippets.", 10,
        {language("solidity", "Solidity", {".sol"}, {}, "solidity", {"solc", "forge"}, {"forge"},
                  {"solidity-language-server"})},
        {
            snippet("solidity", "contract", "contract",
                    "// SPDX-License-Identifier: MIT\npragma solidity ^${1:0.8.24};\n\ncontract ${2:Name} {\n    ${3}\n}\n"),
            snippet("solidity", "func", "function",
                    "function ${1:name}(${2:uint256 value}) external ${3:returns (uint256)} {\n    ${4}\n}\n"),
            snippet("solidity", "event", "event", "event ${1:Updated}(address indexed account, uint256 value);\n"),
            snippet("solidity", "modifier", "modifier", "modifier ${1:onlyOwner}() {\n    require(msg.sender == ${2:owner}, \"${3:not owner}\");\n    _;\n}\n"),
        }));

    out.push_back(manifest(
        "hela.nix", "Nix Language Support", "Systems",
        "Nix syntax, nixd/nil language servers and flake/derivation snippets.", 10,
        {language("nix", "Nix", {".nix"}, {}, "nix", {"nix"}, {}, {"nixd", "nil"})},
        {
            snippet("nix", "flake", "flake.nix",
                    "{\n  description = \"${1:description}\";\n\n  inputs = {\n    nixpkgs.url = \"github:NixOS/nixpkgs/nixos-unstable\";\n  };\n\n  outputs = { self, nixpkgs }: {\n    ${2}\n  };\n}\n"),
            snippet("nix", "derivation", "derivation",
                    "{ pkgs ? import <nixpkgs> {} }:\npkgs.stdenv.mkDerivation {\n  pname = \"${1:name}\";\n  version = \"${2:0.1.0}\";\n  src = ./.;\n}\n"),
        }));
    out.push_back(manifest(
        "hela.gdscript", "GDScript / Godot Support", "Language",
        "GDScript syntax, Godot engine detection, GDScript LS and node snippets.", 10,
        {language("gdscript", "GDScript", {".gd"}, {}, "gdscript", {"godot"}, {"godot"},
                  {"gdscript-language-server"})},
        {
            snippet("gdscript", "func", "function", "func ${1:_ready}() -> void:\n\t${2:pass}\n"),
            snippet("gdscript", "node", "node script",
                    "extends ${1:Node2D}\n\n${2}\n\nfunc _ready() -> void:\n\tpass\n"),
            snippet("gdscript", "signal", "signal", "signal ${1:changed}(value: ${2:int})\n"),
            snippet("gdscript", "class", "class_name", "class_name ${1:Name}\nextends ${2:Node}\n\n${3}\n"),
        }));

    out.push_back(manifest(
        "hela.bazel", "Bazel / Starlark Support", "Build",
        "Starlark/Bazel syntax, bazel/bazelisk detection and build rule snippets.", 10,
        {language("bazel", "Bazel / Starlark", {".bzl", ".bazel"},
                  {"build", "build.bazel", "workspace", "workspace.bazel", "module.bazel"},
                  "python", {}, {"bazel"})},
        {
            snippet("bazel", "cc_library", "cc_library",
                    "cc_library(\n    name = \"${1:lib}\",\n    srcs = [\"${2:lib.cpp}\"],\n    hdrs = [\"${3:lib.h}\"],\n    visibility = [\"//visibility:public\"],\n)\n"),
            snippet("bazel", "cc_binary", "cc_binary",
                    "cc_binary(\n    name = \"${1:app}\",\n    srcs = [\"${2:main.cpp}\"],\n    deps = [\":${3:lib}\"],\n)\n"),
            snippet("bazel", "py_binary", "py_binary",
                    "py_binary(\n    name = \"${1:app}\",\n    srcs = [\"${2:main.py}\"],\n    deps = [\"${3://libs/core}\"],\n)\n"),
        }));

    out.push_back(manifest(
        "hela.prisma", "Prisma Schema Support", "Data",
        "Prisma schema syntax, Prisma Language Server/CLI and model snippets.", 10,
        {language("prisma", "Prisma Schema", {".prisma"}, {}, "prisma", {}, {"prisma"},
                  {"prisma-language-server"})},
        {
            snippet("prisma", "model", "model",
                    "model ${1:User} {\n  id    String @id @default(cuid())\n  email String @unique\n  ${2:name  String?}\n}\n"),
            snippet("prisma", "datasource", "datasource",
                    "datasource db {\n  provider = \"${1:postgresql}\"\n  url      = env(\"DATABASE_URL\")\n}\n"),
            snippet("prisma", "generator", "generator",
                    "generator client {\n  provider = \"prisma-client-js\"\n}\n"),
        }));

    out.push_back(manifest(
        "hela.razor", "Razor / CSHTML Support", "Language",
        "Razor and CSHTML markup with C# expression highlighting and Blazor-ready snippets.", 20,
        {language("razor", "Razor / CSHTML", {".razor", ".cshtml"}, {}, "razor", {"dotnet"},
                  {"dotnet"}, {"omnisharp"})},
        {
            snippet("razor", "page", "Blazor page",
                    "@page \"/${1:counter}\"\n\n<h3>${2:Counter}</h3>\n\n@code {\n    ${3:private int currentCount = 0;}\n}\n"),
            snippet("razor", "component", "Blazor component",
                    "<div class=\"${1:card}\">\n    ${2:@ChildContent}\n</div>\n\n@code {\n    [Parameter] public RenderFragment? ${2:ChildContent} { get; set; }\n}\n"),
            snippet("razor", "if", "@if block", "@if (${1:condition})\n{\n    ${2}\n}\n"),
        }));

    return out;
}

} // namespace hela::ext::builtin
