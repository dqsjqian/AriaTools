#include "viewmodels/NotesVm.h"
#include "aria/reactive/reactive.hpp"

namespace wb::notes {

NotesVm::NotesVm(std::shared_ptr<aria::i18n::LocaleContext> locale, std::shared_ptr<NotesModel> model)
    : locale_(std::move(locale)), notes(model->notes), selectedId(model->selectedId),
      editTitle(model->draftTitle.get()), editBody(model->draftBody.get()),
      hasSelection(model->hasSelection), dirty(model->dirty), status(""),
      addNote([this] {
          if (dirty.get() && !model_->save_current()) return;
          if (model_->create_note()) load_selection_into_editor_();
      }),
      selectNote([this](const std::string& id) {
          if (id == selectedId.get()) return;
          if (dirty.get() && !model_->save_current()) return;
          model_->select(id);
          load_selection_into_editor_();
      }),
      saveNote([this] { (void)model_->save_current(); }, [this] { return hasSelection.get(); }),
      deleteSelected([this] {
          if (model_->delete_current()) load_selection_into_editor_();
      }, [this] { return hasSelection.get(); }),
      model_(std::move(model)) {
    model_->observe_cart();
    track(editTitle.on_changed([this](const std::string& v) { model_->set_title(v); }));
    track(editBody.on_changed([this](const std::string& v) { model_->set_body(v); }));
    track(model_->draftTitle.on_changed([this](const std::string& v) { editTitle.set(v); }));
    track(model_->draftBody.on_changed([this](const std::string& v) { editBody.set(v); }));
    texts_.text(title, "title");
    texts_.text(hint, "hint");
    texts_.text(addLabel, "add");
    texts_.text(saveLabel, "save");
    texts_.text(deleteLabel, "delete");
    texts_.text(unsavedLabel, "unsaved");
    texts_.text(discardLabel, "discard");
    texts_.text(cancelLabel, "cancel");
    texts_.text(titlePlaceholder, "title_placeholder");
    texts_.text(bodyPlaceholder, "body_placeholder");
    texts_.localize([this] { aria::reactive::untracked([this] { refresh_status_(); }); });
    track(notes.on_any_change([this] { refresh_status_(); }));
    track(model_->lastError.on_changed([this](const auto&) { refresh_status_(); }));
}

void NotesVm::discard_and_select(const std::string& id) {
    if (id.empty() || id == selectedId.get()) return;
    model_->select(id);
    load_selection_into_editor_();
}

void NotesVm::on_activate() {
    // A dirty editor remains attached to its original storage scope.
    if (!dirty.get()) (void)model_->reload();
    load_selection_into_editor_();
    refresh_status_();
}

void NotesVm::load_selection_into_editor_() {
    editTitle.set(model_->draftTitle.get());
    editBody.set(model_->draftBody.get());
}

void NotesVm::refresh_status_() {
    if (!model_->lastError.get().empty()) {
        status.set(model_->lastError.get());
        return;
    }
    const auto n = notes.size();
    status.set(n == 0 ? locale_->tr("notes", "empty") :
        locale_->tr("notes", "count_prefix") + std::to_string(n) + locale_->tr("notes", "count_suffix"));
}

std::string NotesVm::display_title(const Note& n) const {
    return n.title.empty() ? locale_->tr("common", "untitled") : n.title;
}
}  // namespace wb::notes
