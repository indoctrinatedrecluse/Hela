#include "syntax/syntax_profiles.hpp"

#include <algorithm>
#include <cctype>
#include <unordered_map>

namespace hela::syntax {

namespace {

std::string lowerText(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::vector<std::string> words(const char* text) {
    std::vector<std::string> out;
    if (!text) {
        return out;
    }
    std::string current;
    for (const char c : std::string_view(text)) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!current.empty()) {
                out.push_back(std::move(current));
                current.clear();
            }
        } else {
            current.push_back(c);
        }
    }
    if (!current.empty()) {
        out.push_back(std::move(current));
    }
    return out;
}

StringDelimiter quote(const char* ch, bool raw = false) {
    return StringDelimiter{ch, ch, false, raw};
}

StringDelimiter triple(const char* ch) {
    return StringDelimiter{std::string(ch) + ch + ch, std::string(ch) + ch + ch, true, true};
}

StringDelimiter backtick(bool multiline = true, bool raw = false) {
    return StringDelimiter{"`", "`", multiline, raw};
}

SyntaxProfile makeProfile(const char* id, const char* display, const char* keywords,
                          const char* types, const char* builtins,
                          std::vector<std::string> lineComments,
                          const char* blockStart = "", const char* blockEnd = "",
                          bool tripleQuotes = false, bool backtickStrings = false,
                          bool caseInsensitive = false, bool markup = false, bool css = false,
                          bool json = false, bool flatKeys = false, bool markdown = false,
                          bool nestedComments = false, bool hashAttribute = false,
                          bool reservedFlag = false, const char* preprocessor = "",
                          const char* decorator = "") {
    (void)reservedFlag;
    SyntaxProfile p;
    p.id = id;
    p.displayName = display;
    p.caseInsensitive = caseInsensitive;
    p.markup = markup;
    p.css = css;
    p.json = json;
    p.flatKeys = flatKeys;
    p.markdown = markdown;
    p.nestedBlockComments = nestedComments;
    p.lineComments = std::move(lineComments);
    p.blockCommentStart = blockStart ? blockStart : "";
    p.blockCommentEnd = blockEnd ? blockEnd : "";
    p.preprocessorPrefix = preprocessor ? preprocessor : "";
    p.decoratorPrefix = decorator ? decorator : "";
    p.hashAttribute = hashAttribute;
    p.strings.push_back(quote("\""));
    p.strings.push_back(quote("'"));
    if (backtickStrings) {
        p.strings.push_back(backtick(true, true));
    }
    if (tripleQuotes) {
        p.strings.push_back(triple("\""));
        p.strings.push_back(triple("'"));
    }
    p.keywords = words(keywords);
    p.types = words(types);
    p.builtins = words(builtins);
    if (caseInsensitive) {
        auto lowerAll = [](std::vector<std::string>& list) {
            for (auto& item : list) {
                item = lowerText(std::move(item));
            }
        };
        lowerAll(p.keywords);
        lowerAll(p.types);
        lowerAll(p.builtins);
    }
    return p;
}

std::vector<SyntaxProfile> buildProfiles() {
    std::vector<SyntaxProfile> profiles;

    profiles.push_back(makeProfile(
        "cpp", "C/C++",
        "alignas alignof and and_eq asm auto bitand bitor bool break case catch char char8_t char16_t "
        "char32_t class compl concept const consteval constexpr constinit const_cast continue co_await "
        "co_return co_yield decltype default delete do double dynamic_cast else enum explicit export extern "
        "false float for friend goto if inline int long mutable namespace new noexcept not not_eq nullptr "
        "operator or or_eq private protected public register reinterpret_cast requires return short signed "
        "sizeof static static_assert static_cast struct switch template this thread_local throw true try "
        "typedef typeid typename union unsigned using virtual void volatile wchar_t while xor xor_eq",
        "size_t ptrdiff_t int8_t int16_t int32_t int64_t uint8_t uint16_t uint32_t uint64_t std string "
        "vector map unordered_map set unordered_set shared_ptr unique_ptr optional variant wstring",
        "abort abs acos asin atan atexit atof atoi atol ceil clock cos cosh ctime exit fabs floor fmod "
        "getchar getenv isalnum isalpha isdigit isspace log log10 log2 malloc memcmp memcpy memset modf "
        "pow printf putchar puts rand remove rename realloc sin sinh snprintf sprintf sqrt srand strcat "
        "strcmp strcpy strerror strlen strncpy strstr time tolower toupper",
        {"//"}, "/*", "*/", false, false, false, false, false, false, false, false, false, false, false,
        "#", "@"));

    profiles.push_back(makeProfile(
        "csharp", "C#",
        "abstract as async await base bool break byte case catch char checked class const continue decimal "
        "default delegate do double else enum event explicit extern false finally fixed float for foreach "
        "goto if implicit in int interface internal is lock long namespace new null object operator out "
        "override params private protected public readonly record ref return sbyte sealed short sizeof "
        "stackalloc static string struct switch this throw true try typeof uint ulong unchecked unsafe "
        "ushort using var virtual void volatile while with yield init required file partial global",
        "bool byte char decimal double dynamic float int long nint nuint object sbyte short string uint "
        "ulong ushort Task List Dictionary IEnumerable ActionResult DbContext",
        "Console Math DateTime Guid StringBuilder Exception ArgumentException InvalidOperationException "
        "Enumerable Path File Directory Stream JsonSerializer",
        {"//"}, "/*", "*/", false, false, false, false, false, false, false, false, false, false, false,
        "#", "@"));

    profiles.push_back(makeProfile(
        "java", "Java",
        "abstract assert boolean break byte case catch char class const continue default do double else "
        "enum extends final finally float for goto if implements import instanceof int interface long "
        "native new open opens package permits private protected public record return sealed short static "
        "strictfp super switch synchronized this throw throws transient true false try uses var void "
        "volatile while yield when",
        "String Integer Long Double Float Boolean Byte Short Character Object List Map Set Optional "
        "Stream LocalDate LocalDateTime Instant BigDecimal BigInteger",
        "System Math Thread Objects Collectors Arrays Collections Files Paths Optional Stream StringBuilder "
        "Exception RuntimeException IllegalArgumentException",
        {"//"}, "/*", "*/", true, false, false, false, false, false, false, false, false, false, false,
        "", "@"));

    profiles.push_back(makeProfile(
        "javascript", "JavaScript",
        "async await break case catch class const continue debugger default delete do else export extends "
        "finally for from function get if import in instanceof let new of return set static super switch "
        "this throw try typeof var void while with yield true false null undefined",
        "Array Object Map Set WeakMap WeakSet Promise Symbol String Number Boolean BigInt Date RegExp "
        "Error JSON Math Proxy Reflect Function",
        "console window document globalThis process require module exports fetch setTimeout setInterval "
        "clearTimeout clearInterval parseInt parseFloat isNaN encodeURIComponent decodeURIComponent",
        {"//"}, "/*", "*/", false, true, false, false, false, false, false, false, false, false, false,
        "", "@"));
    profiles.push_back(makeProfile(
        "typescript", "TypeScript",
        "abstract any as asserts async await boolean break case catch class const constructor continue "
        "debugger declare default delete do else enum export extends false finally for from function get "
        "if implements import in infer instanceof interface is keyof let module namespace never new null "
        "number object of override private protected public readonly require return satisfies set static "
        "string super switch symbol this throw true try type typeof undefined unique unknown var void while "
        "with yield",
        "Array Object Map Set WeakMap WeakSet Promise Record Partial Required Readonly Pick Omit Exclude "
        "Extract Parameters ReturnType Awaited unknown never any",
        "console window document globalThis process require module exports fetch setTimeout setInterval "
        "JSON Math Object Array Promise Date RegExp Error",
        {"//"}, "/*", "*/", false, true, false, false, false, false, false, false, false, false, false,
        "", "@"));

    profiles.push_back(makeProfile(
        "python", "Python",
        "and as assert async await break class continue def del elif else except finally for from global "
        "if import in is lambda nonlocal not or pass raise return try while with yield match case True "
        "False None",
        "int float str bytes bool list dict set tuple frozenset complex bytearray object type Optional "
        "List Dict Set Tuple Any Callable Iterable Sequence Mapping Union",
        "print len range open input enumerate zip map filter sorted reversed sum min max abs round "
        "isinstance issubclass getattr setattr hasattr super property staticmethod classmethod self cls",
        {"#"}, "", "", true, false, false, false, false, false, false, false, false, false, false,
        "", "@"));

    profiles.push_back(makeProfile(
        "rust", "Rust",
        "as async await break const continue crate dyn else enum extern false fn for if impl in let loop "
        "match mod move mut pub ref return self Self static struct super trait true type unsafe use where "
        "while",
        "i8 i16 i32 i64 i128 isize u8 u16 u32 u64 u128 usize f32 f64 bool char str String Vec Option Result "
        "Box Rc Arc HashMap HashSet BTreeMap Path PathBuf",
        "println print format vec panic assert assert_eq matches todo unwind drop clone default into from "
        "iter collect map unwrap expect Some None Ok Err",
        {"//"}, "/*", "*/", false, false, false, false, false, false, false, false, false, true, false,
        "", ""));

    profiles.push_back(makeProfile(
        "go", "Go",
        "break case chan const continue default defer else fallthrough for func go goto if import interface "
        "map package range return select struct switch type var true false nil iota",
        "bool byte complex64 complex128 error float32 float64 int int8 int16 int32 int64 rune string "
        "uint uint8 uint16 uint32 uint64 uintptr any",
        "append cap close copy delete len make new panic print println recover fmt log os http context "
        "strings strconv time sync errors",
        {"//"}, "/*", "*/", false, true, false, false, false, false, false, false, false, false, false,
        "", ""));
    profiles.push_back(makeProfile(
        "elixir", "Elixir",
        "after alias and case catch cond def defdelegate defexception defguard defimpl defmacro defmodule "
        "defp defprotocol defstruct do else end fn for if import in not or quote raise receive require "
        "rescue reraise throw try unless unquote use when with true false nil",
        "Atom BitString Boolean Float Function Integer List Map Nil PID Port Reference Struct Tuple",
        "IO Enum String Keyword Map List Task GenServer Supervisor Agent Registry Process File Path System "
        "Logger Application",
        {"#"}, "", "", false, false, false, false, false, false, false, false, false, false, false,
        "", "@"));

    profiles.push_back(makeProfile(
        "dart", "Dart",
        "abstract as assert async await break case catch class const continue covariant default deferred do "
        "dynamic else enum export extends extension external factory false final finally for Function get if "
        "implements import in interface is late library mixin new null on operator part required rethrow "
        "return sealed set show static super switch sync this throw true try typedef var void when while with "
        "yield",
        "int double num bool String List Map Set Object Iterable Future Stream Widget",
        "print debugPrint asyncScheduler context build setState then catchError toString jsonEncode "
        "jsonDecode",
        {"//"}, "/*", "*/", true, false, false, false, false, false, false, false, false, false, false,
        "", "@"));

    profiles.push_back(makeProfile(
        "kotlin", "Kotlin",
        "abstract actual annotation as break by catch class companion const constructor continue crossinline "
        "data delegate do dynamic else enum expect external false final finally for fun get if import in infix "
        "init inline inner interface internal is lateinit noinline null object open operator out override "
        "package private protected public reified return sealed set super suspend tailrec this throw true try "
        "typealias typeof val var vararg when where while",
        "Any Unit Nothing String Int Long Short Byte Float Double Boolean Char List MutableList Map Set Array "
        "Sequence Flow StateFlow MutableStateFlow",
        "println print listOf mutableListOf mapOf setOf arrayOf lazy require check apply let also run with "
        "launch async viewModel coroutineScope",
        {"//"}, "/*", "*/", true, false, false, false, false, false, false, false, false, true, false,
        "", "@"));

    profiles.push_back(makeProfile(
        "swift", "Swift",
        "actor any as associatedtype async await break case catch class continue convenience default defer "
        "deinit didSet do else enum extension fallthrough false fileprivate final for func get guard if import "
        "in inout internal is isolated lazy let mutating nil nonisolated open operator override precedencegroup "
        "private protocol public repeat required rethrows return self Self set some static struct subscript "
        "super switch throw throws true try typealias unowned var weak where while willSet",
        "Any AnyObject Bool Character Data Date Double Float Int Int64 String UInt URL Array Dictionary Set "
        "Optional Result Error",
        "print debugPrint fatalError min max map compactMap filter reduce forEach Task MainActor "
        "Binding State Published",
        {"//"}, "/*", "*/", true, false, false, false, false, false, false, false, false, true, false,
        "", "@"));
    profiles.push_back(makeProfile(
        "ruby", "Ruby",
        "alias and begin break case class def defined? do else elsif end ensure false for if in module next "
        "nil not or redo rescue retry return self super then true undef unless until when while yield require "
        "require_relative include extend attr_accessor attr_reader attr_writer private protected public",
        "String Integer Float Symbol Array Hash Proc Method Class Module Struct Time",
        "puts print p raise loop lambda proc yield eval send respond_to? format",
        {"#"}, "", "", false, false, false, false, false, false, false, false, false, false, false,
        "", "@"));

    profiles.push_back(makeProfile(
        "php", "PHP",
        "abstract and array as break callable case catch class clone const continue declare default die do "
        "echo else elseif empty enddeclare endfor endforeach endif endswitch endwhile enum eval exit extends "
        "final finally fn for foreach function global goto if implements include include_once instanceof "
        "insteadof interface isset list match namespace new or print private protected public readonly "
        "require require_once return static switch throw trait try unset use var while xor yield true false "
        "null",
        "int float string bool array object mixed callable iterable void never self parent static",
        "strlen count array_map array_filter array_merge json_encode json_decode sprintf printf var_dump "
        "explode implode trim substr str_replace preg_match",
        {"//", "#"}, "/*", "*/", false, false, false, false, false, false, false, false, false, false,
        false, "", ""));
// NOTE: PHP line comments also include #
    profiles.back().lineComments = {"//", "#"};

    profiles.push_back(makeProfile(
        "erlang", "Erlang",
        "after and begin case catch cond end fun if let not of or receive try when bnot band bor bxor bsl "
        "bsr div rem xor true false",
        "atom binary bitstring boolean float function integer list map number pid port reference tuple",
        "io lists maps string binary ets timer gen_server gen_statem spawn self",
        {"%"}, "", "", false, false, false, false, false, false, false, false, false, false, false, "", ""));

    profiles.push_back(makeProfile(
        "scala", "Scala",
        "abstract case catch class def do else enum export extends false final finally for given if "
        "implicit import lazy match new null object opaque open override package private protected return "
        "sealed super then throw trait transparent true try type using val var while with yield",
        "Any AnyRef AnyVal Boolean Byte Char Double Float Int Long Short String Unit Option Either List "
        "Seq Map Set Future",
        "println print require assert Some None Right Left Vector Nil",
        {"//"}, "/*", "*/", true, false, false, false, false, false, false, false, false, true, false,
        "", "@"));
    profiles.push_back(makeProfile(
        "fsharp", "F#",
        "abstract and as assert base begin class default delegate do done downcast downto elif else end "
        "exception extern false finally fixed for fun function global if in inherit inline interface "
        "internal lazy let match member module mutable namespace new not null of open or override private "
        "public rec return static struct then to true try type upcast use val void when while with yield",
        "bool byte char decimal double float int int64 nativeint obj sbyte single string uint32 uint64 "
        "unit option list array seq map set",
        "printfn printf failwith ignore id fst snd Some None Ok Error",
        {"//"}, "(*", "*)", true, false, false, false, false, false, false, false, true, false, false,
        "", ""));

    profiles.push_back(makeProfile(
        "vb", "Visual Basic",
        "AddHandler AddressOf AndAlso As Async Await Boolean ByRef Byte ByVal Call Case Catch CBool CByte "
        "CChar CDate CDbl CDec Char CInt Class CLng CObj Const Continue Decimal Declare Default Delegate Dim "
        "DirectCast Do Double Each Else ElseIf End Enum Error Event Exit False Finally For Friend Function "
        "Get GetType Global GoSub GoTo Handles If Implements Imports In Inherits Integer Interface Is Long "
        "Loop Me Mod Module MustInherit MyBase MyClass Namespace New Next Not Nothing Object Of On Operator "
        "Option Optional Or OrElse Overloads Overridable Overrides ParamArray Partial Private Property "
        "Protected Public RaiseEvent ReadOnly ReDim REM RemoveHandler Resume Return Select Set Shadows Shared "
        "Short Single Static Step Stop String Structure Sub SyncLock Then Throw To True Try TryCast TypeOf "
        "UInteger ULong UShort Using Variant Wend While With WithEvents WriteOnly Xor",
        "String Integer Long Short Byte Boolean Double Single Decimal Object Char Date",
        "Console Math MsgBox CStr CInt CLng CDbl CBool Len Mid Left Right Trim",
        {"'"}, "", "", false, false, true, false, false, false, false, false, false, false, false,
        "", ""));

    profiles.push_back(makeProfile(
        "objectivec", "Objective-C",
        "auto break case char const continue default do double else enum extern float for goto if inline int "
        "long register return short signed sizeof static struct switch typedef union unsigned void volatile "
        "while self super nil YES NO id Class SEL BOOL",
        "NSObject NSString NSArray NSDictionary NSNumber NSData NSError NSURL UIView UIViewController "
        "dispatch_queue_t NSInteger NSInteger CGFloat",
        "alloc init new copy mutableCopy retain release autorelease description count objectForKey "
        "setObject forKey NSLog @property @interface @implementation @end @protocol @selector",
        {"//"}, "/*", "*/", true, false, false, false, false, false, false, false, false, false, false,
        "#", "@"));

    profiles.push_back(makeProfile(
        "lua", "Lua",
        "and break do else elseif end for function goto if in local not or repeat return then until while "
        "true false nil",
        "string number boolean table function thread userdata nil",
        "print pairs ipairs require type tostring tonumber pcall xpcall error assert setmetatable getmetatable "
        "rawget rawset table string math io os coroutine",
        {"--"}, "--[[", "]]", true, false, false, false, false, false, false, false, false, false, false,
        "", ""));
    profiles.push_back(makeProfile(
        "r", "R",
        "if else repeat while function for next break in TRUE FALSE NULL Inf NaN NA library require return",
        "numeric character logical integer double complex list data.frame matrix vector factor",
        "print cat paste c length seq rep mean median sd sum min max apply lapply sapply sapply "
        "ggplot aes dplyr filter mutate select",
        {"#"}, "", "", false, false, false, false, false, false, false, false, false, false, false, "", ""));

    profiles.push_back(makeProfile(
        "julia", "Julia",
        "abstract type mutable struct primitive type where for while if elseif else begin end let do try "
        "catch finally return break continue function macro module baremodule using import export const "
        "global local quote in isa true false nothing missing",
        "Int Int64 Float64 Float32 Bool String Char Vector Matrix Array Dict Set Tuple NamedTuple Union "
        "Any Nothing Missing",
        "println print push! pop! length size map filter reduce sum maximum minimum sort! collect "
        "zeros ones",
        {"#"}, "#=", "=#", true, false, false, false, false, false, false, true, false, false, false,
        "", "@"));

    profiles.push_back(makeProfile(
        "haskell", "Haskell",
        "as case class data default deriving do else family forall foreign hiding if import in infix infixl "
        "infixr instance let mdo module newtype of qualified rec role then type where _",
        "Int Integer Float Double Bool Char String Maybe Either IO List Map Set Text ByteString "
        "Functor Applicative Monad",
        "map filter foldl foldr putStrLn print show read length head tail null const id pure return fmap",
        {"--"}, "{-", "-}", false, false, false, false, false, false, false, false, true, false, false,
        "", ""));

    profiles.push_back(makeProfile(
        "clojure", "Clojure",
        "def defn defmacro defmethod defmulti defonce defprotocol defrecord deftype defstruct fn let letfn "
        "loop recur do if if-let if-not when when-let when-not cond case and or not nil true false try catch "
        "finally throw new set! quote var ns require import use in",
        "String Number Boolean Keyword Symbol PersistentVector PersistentArrayMap Atom Ref Delay Promise",
        "println print pr map filter reduce remove into conj assoc dissoc get get-in update update-in "
        "select-keys first rest next cons concat range apply partial comp juxt",
        {";"}, "", "", false, false, false, false, false, false, false, false, false, false, false, "", ""));

    profiles.push_back(makeProfile(
        "ocaml", "OCaml",
        "and as assert begin class constraint do done downto else end exception external false for fun "
        "function functor if in include inherit initializer lazy let match method module mutable new "
        "nonrec object of open or private rec sig struct then to true try type val virtual when while with",
        "int float bool char string bytes unit list array option result ref exn",
        "print_endline Printf.sprintf failwith raise ignore fst snd Some None Ok Error List List.map",
        {}, "(*", "*)", true, false, false, false, false, false, false, false, true, false, false,
        "", ""));

    profiles.push_back(makeProfile(
        "perl", "Perl",
        "my our local state sub package use no require if elsif else unless while until for foreach given "
        "when continue last next redo return do eval die warn print say open close chomp chop defined "
        "undef ref scalar keys values each exists delete push pop shift unshift splice sort grep map wantarray",
        "scalar array hash coderef globref scalarref arrayref hashref",
        "STDIN STDOUT STDERR ARGV ENV SIG",
        {"#"}, "", "", false, false, false, false, false, false, false, false, false, false, false, "", ""));

    profiles.push_back(makeProfile(
        "zig", "Zig",
        "align allowzero and anyframe anytype asm async await break callconv catch comptime const continue "
        "defer else enum errdefer error export extern fn for if inline linksection noalias noinline nosuspend "
        "opaque or orelse packed pub resume return struct suspend switch test threadlocal try union unreachable "
        "usingnamespace var volatile while",
        "u8 u16 u32 u64 usize i8 i16 i32 i64 isize f16 f32 f64 f80 f128 bool void noreturn type anyerror "
        "comptime_string",
        "std debug print allocator ArrayList HashMap",
        {"//"}, "", "", false, false, false, false, false, false, false, false, false, false, false, "", ""));
    profiles.push_back(makeProfile(
        "nim", "Nim",
        "addr and as asm atomic bind block break case cast concept const continue converter defer discard "
        "distinct div do elif else end enum except export finally for from func generic if import in include "
        "interface is isnot iterator let macro method mixin mod nil not notin object of or out proc ptr raise "
        "ref return shl shr static template try tuple type using var when while xor yield true false",
        "int int8 int16 int32 int64 uint uint8 uint16 uint32 uint64 float float32 float64 bool char string "
        "seq array openArray tuple ref object",
        "echo len inc dec new result",
        {"#"}, "#[", "]#", true, false, false, false, false, false, false, false, true, false, false, "", ""));

    profiles.push_back(makeProfile(
        "crystal", "Crystal",
        "abstract alias and as asm begin break case class def do else elsif end ensure enum extend false "
        "for fun if in include instanceof is_a? lib macro module next nil of out pointerof private protected "
        "require rescue return self sizeof struct super then true type typeof uninitialized union unless "
        "until verbatim when while with yield",
        "Int32 Int64 UInt64 Float64 Bool Char String Symbol Array Hash Tuple NamedTuple Nil Object",
        "puts print raise spawn sleep loop",
        {"#"}, "", "", false, false, false, false, false, false, false, false, false, false, false, "", "@"));

    profiles.push_back(makeProfile(
        "pascal", "Pascal",
        "and array as asm begin case class const constructor destructor div do downto else end except exports "
        "file finalization finally for function goto if implementation in inherited initialization inline "
        "interface is label library mod nil not object of or packed procedure program property raise record "
        "repeat resourcestring set shl shr string then threadvar to try type unit until uses var while with "
        "xor",
        "Integer LongInt Int64 Cardinal Byte Word Boolean Char ShortString AnsiString WideString Real "
        "Double Single Extended Pointer TObject",
        "WriteLn Write ReadLn Inc Dec Length SetLength Assigned FreeAndNil",
        {"//"}, "{", "}", true, false, true, false, false, false, false, false, false, false, false, "", ""));

    profiles.push_back(makeProfile(
        "fortran", "Fortran",
        "allocatable allocate assign associate asynchronous backspace bind block blockdata call case class "
        "close common contains continue cycle data deallocate default deferred dimension do double else "
        "elseif elsewhere end enddo endfile endif endmodule endprogram endselect endsubroutine endtype endwhere "
        "entry enum enumerator equivalence exit external final flush forall format function generic goto if "
        "implicit import in include inquire intent interface intrinsic module namelist none nullify only open "
        "operator optional out parameter pause pointer print private procedure program protected public pure "
        "read recursive result return rewind save select sequence stop subroutine target then type use value "
        "volatile where while write",
        "integer real double precision complex logical character",
        "write print read open close trim len size allocate deallocate",
        {"!"}, "", "", true, false, true, false, false, false, false, false, false, false, false, "", ""));

    profiles.push_back(makeProfile(
        "cobol", "COBOL",
        "accept add alter call cancel close compute configuration continue data delete delete display divide "
        "division else end end-if end-perform end-read end-string end-write environment evaluate exit file "
        "fill finalization function generate go goback identification if initialize initiate input inspect "
        "into invalid is json linkage local-storage merge move multiply not object-computer of on open output "
        "perform picture procedure program-id read record section select set sort source-computer start stop "
        "string subtract times to unstring using value varying when with working-storage write",
        "pic picture comp comp-3 usage",
        "display move accept",
        {"*"}, "", "", false, false, true, false, false, false, false, false, false, false, false, "", ""));

    profiles.push_back(makeProfile(
        "assembly", "Assembly",
        "section global extern segment bits org db dw dd dq dt resb resw resd equ times align default cpu "
        "processor mov add sub mul imul div idiv inc dec and or xor not shl shr sar sal cmp test jmp je jne "
        "jz jnz jl jle jg jge ja jae jb jbe call ret push pop lea nop syscall int hlt loop leave enter",
        "ax bx cx dx si di sp bp al ah bl bh cl ch dl dh rax rbx rcx rdx rsi rdi rsp rbp r8 r9 r10 r11 r12 "
        "r13 r14 r15 xmm0 ymm0 eax ebx ecx edx",
        "main _start printf exit",
        {";"}, "", "", false, false, true, false, false, false, false, false, false, false, false, "", ""));
    profiles.push_back(makeProfile(
        "groovy", "Groovy",
        "abstract as assert boolean break byte case catch char class const continue def default do double "
        "else enum extends false final finally float for goto if implements import in instanceof int "
        "interface long native new null package private protected public return short static strictfp super "
        "switch synchronized this throw throws trait transient true try var void volatile while",
        "String Integer Long Double Float Boolean List Map Set Closure Object GString BigDecimal",
        "println print each collect findAll inject with apply assert require",
        {"//"}, "/*", "*/", true, true, false, false, false, false, false, false, false, false, false,
        "", "@"));

    profiles.push_back(makeProfile(
        "powershell", "PowerShell",
        "begin break catch class continue data define do dynamicparam else elseif end enum exit filter "
        "finally for foreach from function hidden if in param process return static switch throw trap try "
        "until using var while workflow $true $false $null",
        "string int long double bool char decimal array hashtable psobject pscustomobject",
        "Write-Host Write-Output Write-Error Get-Item Get-ChildItem Set-Item Remove-Item New-Item Copy-Item "
        "Move-Item Invoke-Command Invoke-RestMethod Select-Object Where-Object ForEach-Object Measure-Object",
        {"#"}, "<#", "#>", false, false, true, false, false, false, false, false, false, false, false,
        "", "@"));

    profiles.push_back(makeProfile(
        "batch", "Batch",
        "echo set setlocal endlocal if else exist defined not errorlevel goto call exit for in do shift pushd "
        "popd cd mkdir rmdir copy move del ren type start timeout ping findstr",
        "string int",
        "%* %0 %1 %2 %3 %4 %5 %6 %7 %8 %9",
        {"REM", "::"}, "", "", false, false, true, false, false, false, false, false, false, false, false,
        "", ""));

    profiles.push_back(makeProfile(
        "shell", "Shell Script",
        "if then else elif fi case esac for select while until do done in function time coproc return exit "
        "break continue local declare export readonly typeset unset shift source alias unalias trap eval exec "
        "set unset true false",
        "string integer array",
        "echo printf read cd pwd ls cp mv rm mkdir rmdir touch chmod chown grep sed awk cut sort uniq head "
        "tail find xargs test read test [[ ]] $@ $# $? $$ $!",
        {"#"}, "", "", false, false, false, false, false, false, false, false, false, false, false, "", ""));

    profiles.push_back(makeProfile(
        "sql", "SQL",
        "add all alter and any as asc authorization backup begin between by cascade case check column commit "
        "constraint create cross database default delete desc distinct drop else end except exists foreign from "
        "full grant group having if in index inner insert intersect into is join key left like limit not null "
        "offset on or order outer primary procedure references returning revoke right rollback select set table "
        "then transaction trigger union unique update using values view when where with",
        "int integer bigint smallint tinyint decimal numeric float real double precision char varchar text "
        "date time timestamp timestamptz interval boolean uuid json jsonb blob serial bigserial",
        "count sum avg min max coalesce nullif lower upper now current_timestamp substring cast convert trim "
        "length round abs",
        {"--"}, "/*", "*/", false, false, true, false, false, false, false, false, false, false, false, "", ""));
    profiles.push_back(makeProfile(
        "html", "HTML", "", "", "",
        {}, "<!--", "-->", false, false, false, true, false, false, false, false, false, false, false, "", ""));

    profiles.push_back(makeProfile(
        "xml", "XML", "", "", "",
        {}, "<!--", "-->", false, false, false, true, false, false, false, false, false, false, false, "", ""));

    profiles.push_back(makeProfile(
        "css", "CSS", "", "px rem em vh vw percent rgba rgb hsl var calc url", "",
        {"//"}, "/*", "*/", false, false, false, false, true, false, false, false, false, false, false,
        "", "@"));
    profiles.back().strings.clear();
    profiles.back().strings.push_back(quote("\""));
    profiles.back().strings.push_back(quote("'"));

    profiles.push_back(makeProfile(
        "json", "JSON", "true false null", "", "",
        {"//"}, "/*", "*/", false, false, false, false, false, true, false, false, false, false, false, "", ""));

    profiles.push_back(makeProfile(
        "yaml", "YAML", "true false null yes no on off", "", "",
        {"#"}, "", "", false, false, false, false, false, false, true, false, false, false, false, "", ""));
    profiles.push_back(makeProfile(
        "toml", "TOML", "true false", "", "",
        {"#"}, "", "", false, false, false, false, false, false, true, false, false, false, false, "", ""));

    profiles.push_back(makeProfile(
        "markdown", "Markdown", "", "", "",
        {}, "", "", false, false, false, false, false, false, false, true, false, false, false, "", ""));
    profiles.back().strings.clear();

    profiles.push_back(makeProfile(
        "docker", "Dockerfile",
        "from run cmd entrypoint copy add workdir env expose volume user arg label healthcheck shell "
        "onbuild stopsignal maintainer as",
        "", "",
        {"#"}, "", "", false, false, true, false, false, false, false, false, false, false, false, "", ""));

    profiles.push_back(makeProfile(
        "makefile", "Makefile",
        "include define endef ifdef ifndef ifeq ifneq else endif override export unexport private vpath",
        "", "",
        {"#"}, "", "", false, false, false, false, false, false, false, false, false, false, false, "", ""));

    profiles.push_back(makeProfile(
        "cmake", "CMake",
        "cmake_minimum_required project add_executable add_library add_subdirectory add_test add_custom_command "
        "add_custom_target target_link_libraries target_include_directories target_compile_definitions "
        "target_compile_options target_compile_features target_sources find_package find_library "
        "find_program find_file include install set set_property get_target_property get_filename_component "
        "unset option message if elseif else endif foreach endforeach while endwhile function endfunction "
        "macro endmacro return file configure_file execute_process enable_testing enable_language "
        "set_target_properties string list math separate_arguments",
        "", "",
        {"#"}, "", "", false, false, true, false, false, false, false, false, false, false, false, "", ""));

    profiles.push_back(makeProfile(
        "terraform", "HCL / Terraform",
        "terraform provider resource data variable output module locals backend required_providers "
        "dynamic for_each count depends_on lifecycle provisioner connection sensitivity validation "
        "true false null for in if",
        "string number bool list map set object tuple any",
        "file templatefile jsonencode jsondecode join split merge lookup length keys values concat "
        "toset tolist tomap format formatlist",
        {"#", "//"}, "/*", "*/", false, false, false, false, false, false, true, false, false, false, false,
        "", ""));
    profiles.push_back(makeProfile(
        "graphql", "GraphQL",
        "query mutation subscription fragment on type interface union enum input scalar schema extend "
        "directive repeatable implements true false null",
        "ID Int Float String Boolean",
        "__schema __type __typename",
        {"#"}, "", "", true, false, false, false, false, false, false, false, false, false, false, "", "@"));

    profiles.push_back(makeProfile(
        "protobuf", "Protocol Buffers",
        "syntax package import option message enum service rpc returns repeated optional required reserved "
        "extensions extend oneof map to max stream true false",
        "double float int32 int64 uint32 uint64 sint32 sint64 fixed32 fixed64 sfixed32 sfixed64 bool "
        "string bytes",
        "google protobuf Any Timestamp Duration",
        {"//"}, "", "", false, false, true, false, false, false, false, false, false, false, false, "", ""));

    profiles.push_back(makeProfile(
        "solidity", "Solidity",
        "pragma solidity import contract interface library abstract is using for struct enum event error "
        "modifier function constructor fallback receive returns return if else for while do break continue "
        "throw emit new delete try catch unchecked assembly public private internal external pure view "
        "payable virtual override constant immutable memory storage calldata indexed anonymous true false",
        "address bool string bytes uint uint256 int int256 mapping array",
        "msg sender value block timestamp keccak256 abi encodeWithSelector require assert revert "
        "type this super",
        {"//"}, "/*", "*/", false, false, false, false, false, false, false, false, false, false, false, "", ""));

    profiles.push_back(makeProfile(
        "nix", "Nix",
        "assert else if in inherit let or rec then with true false null",
        "int float bool string path list set attrsets derivation package",
        "import builtins mapAttrs map filter foldl toString throw abort derivation stdenv fetchurl "
        "writeText mkDerivation",
        {"#"}, "/*", "*/", false, false, false, false, false, false, false, false, false, true, false, "", ""));

    profiles.push_back(makeProfile(
        "gdscript", "GDScript",
        "and as assert await break breakpoint class class_name const continue elif else enum extends false "
        "for func if in is match namespace not null or pass preload return self signal static super true "
        "var void while yield onready export tool remote master puppet",
        "int float bool String Vector2 Vector3 Array Dictionary Node Node2D Node3D Control Variant Callable "
        "Signal",
        "print push_error get_node preload load instantiate queue_free connect emit_signal",
        {"#"}, "", "", true, false, false, false, false, false, false, false, false, false, false, "", "@"));
    profiles.push_back(makeProfile(
        "prisma", "Prisma Schema",
        "datasource generator model enum view type true false",
        "String Int BigInt Float Decimal Boolean DateTime Json Bytes Unsupported",
        "cuid uuid now autoincrement dbgenerated env",
        {"//"}, "", "", false, false, false, false, false, false, true, false, false, false, false, "", "@"));

    profiles.push_back(makeProfile(
        "razor", "Razor / CSHTML",
        "abstract as async await base bool break byte case catch char checked class const continue decimal "
        "default delegate do double else enum event explicit extern false finally fixed float for foreach "
        "goto if implicit in int interface internal is lock long namespace new null object operator out "
        "override params private protected public readonly record ref return sbyte sealed short sizeof "
        "static string struct switch this throw true try typeof uint ulong unsafe ushort using var virtual "
        "void volatile while yield page code inject model using namespace functions section",
        "bool byte char decimal double dynamic float int long object sbyte short string uint ulong ushort "
        "Task List Dictionary RenderFragment Parameter ComponentBase",
        "Console Math DateTime Guid StringBuilder Exception Enumerable Path File Directory",
        {}, "/*", "*/", false, false, false, true, false, false, false, false, false, false, false, "", "@"));

    profiles.push_back(makeProfile(
        "vue", "Vue",
        "async await break case catch class const continue default delete do else export extends finally "
        "for from function get if import in instanceof let new of return set static super switch this "
        "throw try typeof var void while with yield true false null undefined export default setup lang "
        "template script style ref computed watch onMounted defineProps defineEmits withDefaults",
        "Array Object Map Set Promise String Number Boolean Date RegExp Ref ComputedRef",
        "console fetch useState ref reactive computed watch nextTick",
        {"//"}, "/*", "*/", false, true, false, true, false, false, false, false, false, false, false, "", "@"));

    profiles.push_back(makeProfile(
        "svelte", "Svelte",
        "async await break case catch class const continue default delete do else export extends finally "
        "for from function get if import in instanceof let new of return set static super switch this "
        "throw try typeof var void while with yield true false null undefined script style state derived "
        "effect props bind onclick oninput",
        "Array Object Map Set Promise String Number Boolean Date RegExp",
        "console fetch $state $derived $effect $props $bindable",
        {"//"}, "/*", "*/", false, true, false, true, false, false, false, false, false, false, false, "", "@"));

    profiles.push_back(makeProfile(
        "astro", "Astro",
        "async await break case catch class const continue default delete do else export extends finally "
        "for from function get if import in instanceof let new of return set static super switch this "
        "throw try typeof var void while with yield true false null undefined interface type const export",
        "Array Object Map Set Promise String Number Boolean Date RegExp Props Astro",
        "console fetch Astro",
        {"//"}, "/*", "*/", false, true, false, true, false, false, false, false, false, false, false, "", "@"));

    profiles.push_back(makeProfile(
        "qml", "QML",
        "as break case catch class const continue default delete do else enum export extends finally for "
        "from function get if import in instanceof let new of return set static super switch this throw "
        "try typeof var void while with yield true false null undefined property signal readonly required "
        "on alias default component behavior states transitions",
        "Item Rectangle Text Image Row Column Grid MouseArea ApplicationWindow Window Button ListView "
        "ListView Repeater Timer Connections Component",
        "console log Qt Quick Controls Layouts",
        {"//"}, "/*", "*/", false, false, false, false, false, false, false, false, false, false, false, "", "@"));
    return profiles;
}

} // namespace

const SyntaxProfile* profileById(const std::string& rawId) {
    static const std::vector<SyntaxProfile> profiles = buildProfiles();
    static const std::unordered_map<std::string, std::string> aliases = {
        {"c", "cpp"}, {"c++", "cpp"}, {"cc", "cpp"}, {"h", "cpp"}, {"hpp", "cpp"},
        {"js", "javascript"}, {"jsx", "javascript"}, {"mjs", "javascript"},
        {"ts", "typescript"}, {"tsx", "typescript"}, {"py", "python"}, {"python3", "python"},
        {"rb", "ruby"}, {"rs", "rust"}, {"golang", "go"},
        {"sh", "shell"}, {"bash", "shell"}, {"zsh", "shell"}, {"shellscript", "shell"},
        {"html5", "html"}, {"htm", "html"}, {"svg", "xml"},
        {"scss", "css"}, {"sass", "css"}, {"less", "css"}, {"yml", "yaml"}, {"md", "markdown"},
        {"dockerfile", "docker"}, {"hcl", "terraform"}, {"starlark", "python"}, {"bazel", "python"},
        {"cs", "csharp"}, {"c#", "csharp"}, {"fs", "fsharp"}, {"f#", "fsharp"},
        {"kt", "kotlin"}, {"kts", "kotlin"}, {"ex", "elixir"}, {"exs", "elixir"},
        {"erl", "erlang"}, {"hs", "haskell"}, {"clj", "clojure"}, {"cljs", "clojure"},
        {"ml", "ocaml"}, {"mli", "ocaml"}, {"pl", "perl"}, {"pm", "perl"},
        {"ps1", "powershell"}, {"psm1", "powershell"}, {"bat", "batch"}, {"cmd", "batch"},
        {"vbnet", "vb"}, {"proto", "protobuf"},
    };
    const std::string id = lowerText(rawId);
    std::string resolved = id;
    if (auto it = aliases.find(id); it != aliases.end()) {
        resolved = it->second;
    }
    for (const auto& profile : profiles) {
        if (profile.id == resolved) {
            return &profile;
        }
    }
    return nullptr;
}

std::vector<std::string> profileIds() {
    static const std::vector<SyntaxProfile> profiles = buildProfiles();
    std::vector<std::string> ids;
    ids.reserve(profiles.size());
    for (const auto& profile : profiles) {
        ids.push_back(profile.id);
    }
    return ids;
}

std::string lineCommentForGrammar(const std::string& grammar) {
    static const std::vector<SyntaxProfile> profiles = buildProfiles();
    const std::string id = lowerText(grammar);
    std::string resolved = id;
    if (id == "c") resolved = "cpp";
    else if (id == "js" || id == "jsx") resolved = "javascript";
    else if (id == "ts" || id == "tsx") resolved = "typescript";
    else if (id == "py") resolved = "python";
    else if (id == "sh" || id == "bash" || id == "zsh" || id == "shellscript") resolved = "shell";
    else if (id == "hcl") resolved = "terraform";
    else if (id == "starlark") resolved = "python";
    for (const auto& profile : profiles) {
        if (profile.id == resolved && !profile.lineComments.empty()) {
            return profile.lineComments.front();
        }
    }
    return {};
}


} // namespace hela::syntax
