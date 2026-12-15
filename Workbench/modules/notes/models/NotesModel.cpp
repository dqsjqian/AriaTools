#include "models/NotesModel.h"

#include "module_api/AppEvents.h"
#include "events/CrossModuleEvents.h"
#include "infra/log/Log.h"

#include <chrono>
#include <random>

namespace wb::notes {

namespace {

std::int64_t now_seconds() {
    using namespace std::chrono;
    return duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
}

// Generate a filesystem-safe unique id: timestamp (base 36) + random suffix, containing only [0-9a-z].
NoteId make_note_id() {
    static constexpr char kAlphabet[] = "0123456789abcdefghijklmnopqrstuvwxyz";
    auto to_base36 = [](std::uint64_t value) {
        if (value == 0) return std::string{"0"};
        std::string out;
        while (value > 0) {
            out.push_back(kAlphabet[value % 36]);
            value /= 36;
        }
        return std::string(out.rbegin(), out.rend());
    };

    const auto stamp = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch())
            .count());

    std::random_device device;
    std::mt19937 generator(device());
    std::uniform_int_distribution<int> distribution(0, 35);

    std::string suffix;
    suffix.reserve(6);
    for (int i = 0; i < 6; ++i) suffix.push_back(kAlphabet[distribution(generator)]);

    return "note-" + to_base36(stamp) + "-" + suffix;
}

}  // namespace

std::shared_ptr<Note> NotesModel::find_(const NoteId& id) const {
    if (id.empty()) return nullptr;
    for (auto& note : notes.snapshot()) {
        if (note && note->id == id) return note;
    }
    return nullptr;
}

void NotesModel::set_error_(const NotesError error, std::string message) {
    lastError.set(error == NotesError::None ? std::string{} : std::move(message));
}

void NotesModel::apply_selection_(const Note* note) {
    if (note == nullptr) {
        selectedId.set("");
        draftTitle.set("");
        draftBody.set("");
        hasSelection.set(false);
    } else {
        selectedId.set(note->id);
        draftTitle.set(note->title);
        draftBody.set(note->body);
        hasSelection.set(true);
    }
    dirty.set(false);
}

bool NotesModel::same_storage_() {
    if (service_->storage_scope() == loaded_scope_) return true;
    set_error_(NotesError::InvalidData, "Folder changed. Return to the original folder before saving this draft.");
    return false;
}

bool NotesModel::reload() {
    if (dirty.get() && !same_storage_()) return false;
    auto result = service_->load_all();
    if (!result.ok()) {
        set_error_(result.error, result.message);
        log_error << "reload failed: " << result.message;
        return false;
    }
    lastError.set(result.message);
    const auto scope = service_->storage_scope();
    const auto previous = scope == loaded_scope_ ? selectedId.get() : NoteId{};
    loaded_scope_ = scope;
    std::vector<std::shared_ptr<Note>> loaded;
    loaded.reserve(result.value.size());
    for (auto& note : result.value) loaded.push_back(std::make_shared<Note>(std::move(note)));
    notes.clear();
    notes.insert_range(0, loaded.begin(), loaded.end());
    if (!dirty.get()) apply_selection_(find_(previous).get());
    log_info << "reloaded " << notes.size() << " notes";
    return true;
}

void NotesModel::observe_cart() {
    if (observing_cart_) return;
    observing_cart_ = true;
    using namespace wb::shared::events;
    cart_events_ += bus_.subscribe<ItemAddedToCart>([this](const ItemAddedToCart& ev) {
        append_note_("[cart] " + ev.productName, "Added " + ev.productName +
                     " (price: " + std::to_string(ev.price) + ", qty: " + std::to_string(ev.qty) + ")", false);
    });
    cart_events_ += bus_.subscribe<ItemQtyChanged>([this](const ItemQtyChanged& ev) {
        append_note_("[cart] qty changed: " + ev.productName,
                     "Quantity for " + ev.productName + " changed.", false);
    });
    cart_events_ += bus_.subscribe<OrderPlaced>([this](const OrderPlaced& ev) {
        append_note_("[cart] order placed: " + ev.orderId, "Order " + ev.orderId +
                     " (" + std::to_string(ev.itemCount) + " items, total: " + std::to_string(ev.total) + ")", false);
    });
}

bool NotesModel::create_note() {
    if (service_->storage_scope() != loaded_scope_ && !reload()) return false;
    return append_note_({}, {}, true);
}

bool NotesModel::append_note_(std::string title, std::string body, bool select) {
    Note note;
    note.id = make_note_id();
    note.title = std::move(title);
    note.body = std::move(body);
    note.updatedAt = now_seconds();

    auto saved = service_->save(note);
    if (!saved.ok()) {
        set_error_(saved.error, saved.message);
        log_error << "create failed: " << saved.message;
        return false;
    }
    set_error_(NotesError::None, {});

    // A background log belongs to the new workspace, not the old editor.
    if (loaded_scope_ != service_->storage_scope()) {
        bus_.publish(wb::events::NoteSaved{note.id});
        return true;
    }
    auto shared = std::make_shared<Note>(note);
    notes.insert(0, shared);
    if (select) apply_selection_(shared.get());
    bus_.publish(wb::events::NoteSaved{note.id});
    log_info << "created note " << note.id;
    return true;
}

void NotesModel::select(const NoteId& id) {
    if (!same_storage_()) return;
    if (id.empty()) { apply_selection_(nullptr); return; }
    const auto note = find_(id);
    if (!note) {
        set_error_(NotesError::NotFound, "note no longer exists");
        return;
    }
    apply_selection_(note.get());
}

void NotesModel::set_title(const std::string& title) {
    if (!hasSelection.get()) return;
    if (draftTitle.get() == title) return;
    draftTitle.set(title);
    dirty.set(true);
}

void NotesModel::set_body(const std::string& body) {
    if (!hasSelection.get()) return;
    if (draftBody.get() == body) return;
    draftBody.set(body);
    dirty.set(true);
}

bool NotesModel::save_current() {
    if (!hasSelection.get() || !same_storage_()) return false;
    const NoteId id = selectedId.get();
    auto existing = find_(id);
    if (!existing) {
        set_error_(NotesError::NotFound, "selected note no longer exists");
        return false;
    }

    Note updated = *existing;
    updated.title = draftTitle.get();
    updated.body = draftBody.get();
    updated.updatedAt = now_seconds();
    auto saved = service_->save(updated);
    if (!saved.ok()) {
        set_error_(saved.error, saved.message);
        log_error << "save failed for " << id << ": " << saved.message;
        return false;
    }
    set_error_(NotesError::None, {});

    // Use replace_at to update the list item in place: Note is a plain data struct with no self-change signal,
    // so writing *existing directly would not trigger an ObservableList notification and the list title would not refresh.
    // replace_at emits a Replace event, driving the View to rebuild the list and show the latest title.
    for (std::size_t i = 0; i < notes.size(); ++i) {
        if (auto item = notes.at(i); item && item->id == id) {
            notes.replace_at(i, std::make_shared<Note>(updated));
            break;
        }
    }
    dirty.set(false);
    bus_.publish(wb::events::NoteSaved{updated.id});
    log_info << "saved note " << updated.id << " (title=\"" << updated.title << "\")";
    return true;
}

bool NotesModel::delete_current() {
    if (!hasSelection.get() || !same_storage_()) return false;
    const NoteId id = selectedId.get();

    auto removed = service_->remove(id);
    if (!removed.ok()) {
        set_error_(removed.error, removed.message);
        log_error << "delete failed for " << id << ": " << removed.message;
        return false;
    }
    set_error_(NotesError::None, {});

    for (std::size_t i = 0; i < notes.size(); ++i) {
        auto note = notes.at(i);
        if (note && note->id == id) {
            notes.remove_at(i);
            break;
        }
    }
    apply_selection_(nullptr);
    log_info << "deleted note " << id;
    return true;
}

bool NotesModel::import_attachment(const std::string& sourcePath,
                                   std::string& outRelativePath) {
    if (!hasSelection.get()) {
        set_error_(NotesError::InvalidData, "no note selected for attachment");
        return false;
    }
    if (!same_storage_()) return false;
    auto result = service_->import_attachment(selectedId.get(), sourcePath);
    if (!result.ok()) {
        set_error_(result.error, result.message);
        return false;
    }
    set_error_(NotesError::None, {});
    outRelativePath = result.value;
    return true;
}

}  // namespace wb::notes
