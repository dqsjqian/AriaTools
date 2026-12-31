#pragma once
//
// NotesVm — The notes view model. Only maintains page-level reactive state and Commands;
// list/selection/edit/save/delete and other business logic is fully delegated to NotesModel. The View only binds to the VM.
//
#include "aria/aria.hpp"
#include "aria/binding/view_model.hpp"
#include "aria/i18n/i18n.hpp"
#include "aria/subscription.hpp"
#include "models/NotesModel.h"

#include <memory>

namespace wb::notes {

class NotesVm final : public aria::binding::ViewModel {
    std::shared_ptr<aria::i18n::LocaleContext> locale_;

public:
    explicit NotesVm(std::shared_ptr<aria::i18n::LocaleContext> locale, std::shared_ptr<NotesModel> model);

    // List and edit state (forwarded from the Model, for the View to bind).
    aria::ObservableList<Note>& notes;
    aria::Property<std::string>& selectedId;
    aria::Property<std::string>  editTitle;
    aria::Property<std::string>  editBody;
    aria::Property<bool>&        hasSelection;
    aria::Property<bool>&        dirty;
    aria::Property<std::string>  status;   ///< Dynamic: recomputed on language + list size

    // Commands
    aria::Command<>            addNote;
    aria::Command<std::string> selectNote;   ///< Parameter: note id
    aria::Command<>            saveNote;
    aria::Command<>            deleteSelected;

    // UI text (updates on language change)
    aria::Property<std::string> title;
    aria::Property<std::string> hint;
    aria::Property<std::string> addLabel;
    aria::Property<std::string> saveLabel;
    aria::Property<std::string> deleteLabel;
    aria::Property<std::string> unsavedLabel;
    aria::Property<std::string> discardLabel;
    aria::Property<std::string> cancelLabel;

    // Only after an explicit discard decision by the host view.
    void discard_and_select(const std::string& id);
    aria::Property<std::string> titlePlaceholder;
    aria::Property<std::string> bodyPlaceholder;

    /// Display title for the list (empty title → localized "untitled").
    [[nodiscard]] std::string display_title(const Note& n) const;
    void on_activate() override;

private:
    void refresh_status_();
    void load_selection_into_editor_();

    std::shared_ptr<NotesModel> model_;

    aria::i18n::TextBindings texts_{locale_, "notes"};  // last
};

}  // namespace wb::notes