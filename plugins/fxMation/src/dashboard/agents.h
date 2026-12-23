// The AI tab's backend (spec 5.5): which agents are installed, the claude command line and its MCP
// config, the stream-json line parsers, and RunManager, which runs one agent at a time in a Job
// object, normalizes its output into events for the page and keeps a short history.
//
// Restriction (spec 5.5): the agent may use the fxMation MCP tools and read files, nothing else.
//   claude: --strict-mcp-config + a temporary --mcp-config naming only fxMation-mcp.exe, the allow-list
//           of the 9 fxMation tools by name (kAllowedTools, never fx_read_memory) + Read Glob Grep, a
//           deny-list (kDeniedTools) that beats the user's own permissions.allow rules, and
//           --permission-mode dontAsk so that a user whose default mode is "auto" (a classifier that
//           may approve other tools) still gets every other tool denied.
//   agy:    agy 1.6.x has no per-run MCP config and no tool allow-list (`agy mcp add` writes the user's
//           global config; --settings is undocumented), so it is listed as not available.
//
// Threads: every public member of RunManager is safe from any thread. Sinks run under the manager's
// lock and must not block or call back into it.
#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

namespace fxd {

class App;

struct ModelInfo {
    std::string id, label;
};

struct AgentInfo {
    std::string name, exe, version;  // exe: absolute path (UTF-8), empty when not on PATH
    bool available = false;
    std::string reason;  // why not available
    // Sign-in state from the CLI's own status command: true/false, nullopt = unknown (not installed, the
    // probe failed or timed out). Never holds an account name, e-mail or token.
    std::optional<bool> signed_in;
    std::string auth_method;  // "claude.ai", ... as the CLI reports it; empty when unknown
    std::string login_hint;   // the command that signs in ("claude auth login"); empty when there is none
    std::vector<ModelInfo> models;
};

constexpr char kAgyNotAvailable[] = "cannot restrict agy to the fxMation tools";

// What a sign-in probe found out.
struct SignInState {
    std::optional<bool> signed_in;
    std::string method;
};
// Reads the output of `claude auth status --json` ({"loggedIn": bool, "authMethod": "..."}); everything
// else in it (e-mail, organization, ...) is dropped. Not JSON or no "loggedIn" boolean: unknown. Never throws.
SignInState parse_claude_auth_status(std::string_view output);
// Reads the exit code and output of `agy login --status` (0 = signed in, 1 = signed out; keeps only
// the method inside parentheses, e.g. "Google OAuth", never the e-mail). Never throws.
SignInState parse_agy_auth_status(unsigned long exit_code, std::string_view output);
// Reads the tab-separated lines of `agy models` ("<id>\t<label>"). Never throws.
std::vector<ModelInfo> parse_agy_models(std::string_view output);
// Replaces the real probe (which runs `claude auth status --json`, 10 s limit) so tests never start the
// CLI. The probe gets claude's exe path (empty when claude is not on PATH) and is called whether or not
// claude was found. An empty function restores the real probe. Clears the detection cache.
using SignInProbe = std::function<SignInState(const std::string& exe)>;
void set_sign_in_probe_for_test(SignInProbe probe);

// claude and agy, found on PATH as CreateProcess would (SearchPathW, .exe before .cmd), with the first
// line of `<exe> --version` (5 s limit) and, for claude, its sign-in state. Cached for 5 minutes unless
// `refresh`.
std::vector<AgentInfo> detect_agents(bool refresh = false);
// Probes installed CLIs in a detached background thread so the AI tab opens without waiting.
void warm_agent_cache();

// Runs a short command line: its output (stdout + stderr), or nullopt when it cannot start, exits with a
// code other than 0, or takes longer than timeout_ms (the whole process tree is then killed).
std::optional<std::string> run_capture(const std::wstring& cmdline, unsigned long timeout_ms);

// Tools the agent never gets, whatever the user's settings allow: shell, file writes, web, subagents,
// and the fxMation memory reader.
inline constexpr const wchar_t* kDeniedTools[] = {L"Bash",     L"PowerShell", L"Write",    L"Edit",
                                                  L"MultiEdit", L"NotebookEdit", L"WebFetch", L"WebSearch",
                                                  L"Task",     L"Agent",      L"mcp__fxMation__fx_read_memory"};

// claude's arguments (without the program): -p --output-format stream-json --verbose
// --strict-mcp-config --mcp-config <file> --allowedTools mcp__fxMation__<each of kAllowedTools> Read
// Glob Grep --disallowedTools <kDeniedTools> --permission-mode dontAsk [--model m] [--resume id]. The
// prompt goes to stdin, never here.
std::vector<std::wstring> claude_args(const std::wstring& mcp_config, const std::string& model, const std::string& resume,
                                      const std::string& effort = "");
// agy's arguments (without the program): -p <prompt> --output-format stream-json --mode auto
// [--model m] [--effort e] [--conversation id] --add-dir <workdir>.
std::vector<std::wstring> agy_args(const std::wstring& prompt, const std::wstring& workdir, const std::string& model,
                                   const std::string& resume, const std::string& effort = "");

// {"mcpServers":{"fxMation":{"command":<absolute mcp_exe>,"args":[]}}}
std::string mcp_config_json(const std::filesystem::path& mcp_exe);

// One stream-json line of `claude -p --output-format stream-json --verbose` as page events:
//   {type:"text", text}                       assistant text
//   {type:"tool", name, summary}              a tool call; name without "mcp__fxMation__", summary =
//                                             short args ("[AC] [1] [+]" for fx_press keys)
//   {type:"result", text, conversation_id, is_error, cost?}  the final line
//   {type:"error", text}                      a line that is not JSON (stderr shares the pipe), or a
//                                             failed result
// Other lines (system, user tool results, rate limits, thinking) give no event. Never throws.
std::vector<nlohmann::json> parse_claude_line(std::string_view line);
// agy is never run (see above); its parser only turns a non-empty line into a text event.
std::vector<nlohmann::json> parse_agy_line(std::string_view line);

// Input rules of POST /api/ai/run. The prompt is counted in Unicode code points of its UTF-8 text.
constexpr size_t kMaxPromptChars = 32000;
size_t utf8_length(std::string_view s);
// At most `max_chars` code points, never cutting a UTF-8 sequence.
std::string utf8_truncate(std::string_view s, size_t max_chars);
// Empty, or a value that can never read as a flag (both follow a flag; --resume's value is optional).
bool valid_model(std::string_view);   // ^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$
bool valid_resume(std::string_view);  // canonical UUID: 8-4-4-4-12 hex digits

// This process's environment block without the variables that bind a child to the Claude Code session
// that launched the dashboard: CLAUDECODE, CLAUDE_CODE_ENTRYPOINT, CLAUDE_CODE_SSE_PORT,
// CLAUDE_CODE_SESSION_ID and every CLAUDE_CODE_MESSAGING_* / CLAUDE_AGENT_SDK_* (names compared
// without case). User settings (CLAUDE_CODE_USE_*, ANTHROPIC_*, PATH, ...) stay. NUL-separated,
// double-NUL terminated, for CREATE_UNICODE_ENVIRONMENT.
std::wstring child_environment();

// The command line that runs `exe` with `args`, each argument quoted for the C runtime. A .cmd/.bat
// runs through `cmd.exe /d /s /c "..."` with every argument in double quotes; there an argument with
// a character cmd.exe would still expand or break on (" % ! CR LF) throws std::invalid_argument.
std::wstring command_line(const std::filesystem::path& exe, const std::vector<std::wstring>& args);

// History entries kept (newest first) and the stored lengths.
constexpr size_t kHistoryMax = 40, kHistoryPromptChars = 2000, kHistoryTextChars = 4000;
constexpr size_t kHistoryFullBytes = 200 * 1024;  // text_full cap (bytes, cut at a UTF-8 boundary)

class RunManager {
public:
    // Called under the manager's lock with ("text" | "tool" | "result" | "error" | "end", JSON). "end"
    // ({status}) is the last event of a run. It must not block; false drops the subscriber.
    using Sink = std::function<bool(std::string_view event, std::string_view data)>;

    // history_file: JSON array of past runs (read now, rewritten at each run end). workdir: the
    // agent's working folder (created when missing). mcp_exe: fxMation-mcp.exe.
    // agent_command_override (tests only): run this command line instead of claude; "{config}" in it
    // becomes the quoted path of the run's temporary MCP config.
    RunManager(std::filesystem::path history_file, std::filesystem::path workdir, std::filesystem::path mcp_exe,
               std::wstring agent_command_override = {});
    ~RunManager();  // shutdown()
    RunManager(const RunManager&) = delete;
    RunManager& operator=(const RunManager&) = delete;

    // Starts a run and returns its id. ApiError 400: unknown or unavailable agent, prompt not 1..32000
    // chars, bad model or resume id; 409: a run is going; 500: the agent could not start; 503 after
    // shutdown().
    std::string start(const std::string& agent, const std::string& prompt, const std::string& model,
                      const std::string& resume, const std::string& effort = "");
    // Kills the run's whole process tree (TerminateJobObject). False when it already ended.
    // ApiError 404 for an unknown id.
    bool cancel(const std::string& id);
    // Replays the run's past events to `sink`, then sends new ones; a finished run replays and ends at
    // once. Returns the subscription id. ApiError 404 for an unknown id.
    int subscribe(const std::string& id, Sink sink);
    // When it returns, the sink is never called again. Unknown ids are ignored.
    void unsubscribe(const std::string& id, int sub);
    // The last 40 runs, newest first: {id, agent, model, prompt, started, ended, duration_ms, status,
    // text (short), text_full (the whole result, at most kHistoryFullBytes), conversation_id, cost}.
    // status: done | error | cancelled.
    nlohmann::json history() const;
    // Removes one finished run from the history (and rewrites the history file). ApiError 404 for an
    // unknown id, 409 while that run is still going, 500 when the file cannot be written (the entry stays).
    void remove_history(const std::string& id);
    // Removes every finished run (the one going, which is not in the history yet, is untouched) and
    // rewrites the file. Returns how many were removed.
    size_t clear_history();
    // One history entry (with text_full). ApiError 404 for an unknown id.
    nlohmann::json history_entry(const std::string& id) const;
    // The id of the run going now, or empty.
    std::string running() const;
    // The working folder where runs and uploaded prompt attachments live (thread-safe).
    std::filesystem::path workdir() const;
    // Updates the working folder live when the user opens a different workspace folder.
    void set_workdir(std::filesystem::path dir);
    // Cancels a running run, waits for it to end (history written, streams ended). Later start() and
    // subscribe() get ApiError 503. Safe to call more than once.
    void shutdown();

    struct Run;

private:
    void run_thread(std::shared_ptr<Run> run);
    void finish(const std::shared_ptr<Run>& run, unsigned long exit_code);
    void publish_locked(Run& run, const std::string& event, const std::string& data);
    // Writes `history` to the file (atomically); false, with the reason on stderr, when it cannot.
    bool write_history_locked(const nlohmann::json& history);

    const std::filesystem::path history_file_, mcp_exe_;
    std::filesystem::path workdir_;
    const std::wstring override_;

    mutable std::mutex m_;
    std::map<std::string, std::shared_ptr<Run>> runs_;  // the last kHistoryMax runs of this server
    std::vector<std::string> order_;                     // run ids, oldest first
    nlohmann::json history_ = nlohmann::json::array();   // newest first
    bool active_ = false;    // a run is starting or going (start() reserves it)
    bool stopped_ = false;   // shutdown() ran
    std::string running_id_;
    std::thread thread_;     // the current or last run's thread
    int next_sub_ = 1;
};

// The AI tab's API (spec 5.5):
//   GET  /api/agents[?refresh=1]   {agents: [{name, exe, version, available, reason, signed_in (true | false
//                                  | null), auth_method, login_hint}], running: id | null}
//   POST /api/ai/run {agent, prompt, model?, conversation_id?}  {id}; 409 when the agent is signed out
//                                  (signed_in === false) or a run is going
//   POST /api/ai/<id>/cancel       {ok: cancelled now}
//   GET  /api/ai/<id>/events       SSE: past events, then live ones, then "end"; a heartbeat comment
//                                  every kSseHeartbeatMs
//   GET  /api/ai/history           {runs: history() without text_full}
//   GET  /api/ai/history?id=<id>   {entry: the run with text_full}; 404 unknown
//   DELETE /api/ai/history?id=<run id>  {ok}; 400 without id, 404 unknown, 409 while that run is going, 500 file not written
//   POST /api/ai/history/clear     {ok, removed}: finished runs only; 500 when the file cannot be written
void add_ai_routes(App& app, std::shared_ptr<RunManager> runs);

}  // namespace fxd
