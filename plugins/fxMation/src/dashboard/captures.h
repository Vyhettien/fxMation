// The Library tab's file access (spec 5.5, 5.9): list the captures folder, turn a page-supplied relative
// path into a file that is certainly inside it, open or reveal a file, and move one to the Recycle Bin.
//
// Security: every path the page sends goes through safe_capture_path() before any of open_capture(),
// recycle() or the file route sees it. The page can name only png/gif/mp4/jpg files at most one folder
// deep, and the canonical file (links and junctions resolved) must lie inside the canonical root.
#pragma once
#include <filesystem>
#include <functional>
#include <mutex>
#include <vector>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace fxd {

// The kind of a capture file from its extension (case-insensitive): "png", "gif", "mp4" or "jpg";
// empty for anything else (the Library shows and serves nothing else).
std::string capture_kind(const std::filesystem::path& file);

// Files under `root` and its direct subfolders (depth <= 1), kinds png gif mp4 jpg, newest first (then
// by path): [{path: "sub/a.png", name: "a.png", folder: "sub" ("" at the top), kind, bytes, mtime}]. Paths
// are UTF-8 with '/' separators, as safe_capture_path() takes them back. mtime is Unix time in
// milliseconds. Links and junctions (files or folders) are skipped. A missing root gives [] and is not
// created.
nlohmann::json list_captures(const std::filesystem::path& root);

// {count, newest_mtime_ms}: how many files list_captures() lists and the newest mtime among them (0 when
// none). Cheap enough to poll every few seconds: the folder is scanned without per-file path checks and
// the full listing only runs again when a name, size or time changed.
nlohmann::json captures_summary(const std::filesystem::path& root);

// The canonical file that `rel` names under `root`, or nullopt. `rel` is used as given: it is never
// percent-decoded again (the HTTP layer decoded the query value once). Refused: empty or over 1024
// bytes, invalid UTF-8, control bytes or NUL, '\\', ':' (drive letters, UNC, streams), wildcard
// characters, a leading '/', empty / "." / ".." segments, segments ending in '.' or ' ', more than two
// segments, a kind other than png/gif/mp4/jpg, anything that is not an existing regular file, and a file
// whose canonical path (links and junctions resolved) is not inside the canonical root.
std::optional<std::filesystem::path> safe_capture_path(const std::filesystem::path& root, std::string_view rel);

// Opens `file` with its default app (ShellExecuteW "open"), or with `reveal` shows it selected in
// Explorer (explorer.exe /select,"<file>"). Only call it with a path from safe_capture_path(). Runs on
// a thread of its own with COM initialized (STA). Throws std::runtime_error on failure.
void open_capture(const std::filesystem::path& file, bool reveal);

// Why rename_capture() refused; the route answers 400 (bad name) or 409 (name taken).
struct RenameRefused : std::runtime_error {
    int status;
    RenameRefused(int s, const std::string& what) : std::runtime_error(what), status(s) {}
};

// `name` as a plain Windows file name, wide: UTF-8, 1 to `max_bytes` bytes, no control bytes, none of
// \\ / : * ? " < > |, not ending in '.' or ' ', not a device name (CON, NUL, COM1...), something before
// the first dot. Throws RenameRefused(400) with the reason otherwise.
std::wstring checked_plain_name(std::string_view name, size_t max_bytes);

// Renames `file` (from safe_capture_path) to `new_name` in the same folder and returns the new path
// relative to `root` ('/' separators, as list_captures gives it). `new_name` is a plain file name:
// UTF-8, 1-200 bytes, no control bytes, none of \ / : * ? " < > |, not ending in '.' or ' ', not a
// Windows device name (CON, NUL, COM1...), and with the same kind (extension) as `file`. Never
// replaces an existing file (409). A change of letter case only is allowed. Throws RenameRefused for a
// refused name and std::runtime_error when Windows cannot rename the file.
std::string rename_capture(const std::filesystem::path& root, const std::filesystem::path& file,
                           std::string_view new_name);

// recycle() refused because the delete would be permanent (no Recycle Bin on the drive, recycling turned
// off, a file too large for the bin). The file is untouched. The route answers 409.
struct NotRecyclable : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// The decision recycle()'s progress sink makes in IFileOperationProgressSink::PreDeleteItem: the shell
// may go ahead only when it will recycle the item (TSF_DELETE_RECYCLE_IF_POSSIBLE set in the transfer
// flags). Without it the delete would destroy the item, so it is cancelled.
bool delete_would_recycle(unsigned long transfer_flags);

// Moves `file` to the Recycle Bin with IFileOperation (FOFX_RECYCLEONDELETE, no UI of any kind), on a
// thread of its own with COM initialized (STA). Never deletes for good: throws NotRecyclable, with the
// file still on disk, when the drive has no Recycle Bin (SHQueryRecycleBinW on the volume root) or the
// shell announces a permanent delete (PreDeleteItem without TSF_DELETE_RECYCLE_IF_POSSIBLE: cancelled).
// Throws std::runtime_error on any other failure, and, as a last-resort report, if the shell destroyed
// the file anyway (PostDeleteItem with no Recycle Bin item).
void recycle(const std::filesystem::path& file);


// ---- Folder organization & splitting ------------------------------------------------------------

std::wstring safe_folder_name(std::string_view name);
nlohmann::json list_folders(const std::filesystem::path& root);
std::string create_folder(const std::filesystem::path& root, std::string_view name);
std::string rename_folder(const std::filesystem::path& root, std::string_view old_name, std::string_view new_name);
void recycle_folder(const std::filesystem::path& root, std::string_view name);
nlohmann::json move_captures(const std::filesystem::path& root, const std::vector<std::string>& rel_paths,
                             std::string_view target_folder, bool create_if_missing = true);
nlohmann::json organize_captures(const std::filesystem::path& root, std::string_view mode,
                                 const std::vector<std::string>& rel_paths, bool include_subfolders, bool dry_run);

// ---- Live workspace store (open existing capture/project folder anywhere on disk) ---------------

std::optional<std::filesystem::path> pick_folder_dialog();

class WorkspaceStore {
public:
    using OnChange = std::function<void(const std::filesystem::path&)>;

    WorkspaceStore(std::filesystem::path default_root, std::filesystem::path persist_file = {}, OnChange on_change = {});

    std::filesystem::path active() const;
    std::filesystem::path default_root() const;
    bool is_default() const;

    nlohmann::json select(std::string_view raw_path);
    nlohmann::json reset_default();
    nlohmann::json remove_recent(std::string_view raw_path);
    nlohmann::json to_json() const;

private:
    void load_locked();
    void save_locked() const;
    void add_recent_locked(const std::filesystem::path& p);
    nlohmann::json to_json_locked() const;

    mutable std::mutex m_;
    std::filesystem::path default_root_;
    std::filesystem::path active_root_;
    std::filesystem::path persist_file_;
    std::vector<std::filesystem::path> recent_;
    OnChange on_change_;
};

}  // namespace fxd
