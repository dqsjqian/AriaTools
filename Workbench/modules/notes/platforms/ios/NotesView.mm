#include "NotesView.h"
#include "support/IosUi.h"
#include "viewmodels/NotesVm.h"

#include "aria/binding/binding_engine.hpp"

namespace wb::notes::iosview {

NotesView::NotesView(NotesVm& vm, aria::binding::BindingEngine& be)
    : vc_(nil) {
    UILabel*     title  = wb::ios::ui::make_title(@"");
    UILabel*     hint   = wb::ios::ui::make_label(@"");
    UILabel*     status = wb::ios::ui::make_label(@"");
    UITextField* editTitle = wb::ios::ui::make_field(@"");
    UITextField* editBody  = wb::ios::ui::make_field(@"");
    UIButton*    add    = wb::ios::ui::make_button(@"");
    UIButton*    save   = wb::ios::ui::make_button(@"");
    UIButton*    del    = wb::ios::ui::make_button(@"");

    UIButton* choose = wb::ios::ui::make_button(@"");
    vc_ = wb::ios::ui::make_stack_vc(
        @[title, hint, status, choose, editTitle, editBody, add, save, del]);
    be.bind_text_oneway(vm.title, wb::ios::ui::view_for(choose));
    if (@available(iOS 14.0, *)) {
        __weak UIButton* weakButton = choose;
        auto owner = vm.weak_from_this();
        __weak UIViewController* weakController = vc_;
        auto rebuild = [weakButton, weakController, owner] {
            auto base = owner.lock();
            if (!base || !weakButton) return;
            auto& model = static_cast<NotesVm&>(*base);
            NSMutableArray<UIMenuElement*>* entries = [NSMutableArray array];
            for (const auto& note : model.notes.snapshot()) {
                const auto noteId = note->id;
                NSString* label = [NSString stringWithUTF8String:model.display_title(*note).c_str()];
                [entries addObject:[UIAction actionWithTitle:label image:nil identifier:nil handler:^(__unused UIAction* action) {
                    auto current = owner.lock();
                    if (!current) return;
                    auto& editor = static_cast<NotesVm&>(*current);
                    const auto original = editor.selectedId.get();
                    if (original == noteId) return;
                    if (!editor.dirty.get()) { editor.selectNote.execute(noteId); return; }
                    auto* prompt = [UIAlertController alertControllerWithTitle:
                        [NSString stringWithUTF8String:editor.unsavedLabel.get().c_str()]
                        message:nil preferredStyle:UIAlertControllerStyleAlert];
                    auto decide = ^(BOOL discard) {
                        if (auto live = owner.lock()) {
                            auto& vm = static_cast<NotesVm&>(*live);
                            if (vm.selectedId.get() != original) return;
                            if (discard) vm.discard_and_select(noteId);
                            else vm.selectNote.execute(noteId);
                        }
                    };
                    [prompt addAction:[UIAlertAction actionWithTitle:[NSString stringWithUTF8String:editor.saveLabel.get().c_str()]
                        style:UIAlertActionStyleDefault handler:^(__unused UIAlertAction* a) { decide(NO); }]];
                    [prompt addAction:[UIAlertAction actionWithTitle:[NSString stringWithUTF8String:editor.discardLabel.get().c_str()]
                        style:UIAlertActionStyleDestructive handler:^(__unused UIAlertAction* a) { decide(YES); }]];
                    [prompt addAction:[UIAlertAction actionWithTitle:[NSString stringWithUTF8String:editor.cancelLabel.get().c_str()]
                        style:UIAlertActionStyleCancel handler:nil]];
                    [weakController presentViewController:prompt animated:YES completion:nil];
                }]];
            }
            weakButton.menu = [UIMenu menuWithTitle:@"" children:entries];
            weakButton.showsMenuAsPrimaryAction = YES;
        };
        list_sub_ = vm.notes.on_any_change(rebuild);
        rebuild();
    }

    be.bind_text_oneway(vm.title, wb::ios::ui::view_for(title));
    be.bind_text_oneway(vm.hint, wb::ios::ui::view_for(hint));
    be.bind_text_oneway(vm.status, wb::ios::ui::view_for(status));
    be.bind_enabled(vm.hasSelection, wb::ios::ui::view_for(editTitle));
    be.bind_enabled(vm.hasSelection, wb::ios::ui::view_for(editBody));
    be.bind_text(vm.editTitle, wb::ios::ui::view_for(editTitle));
    be.bind_text(vm.editBody, wb::ios::ui::view_for(editBody));
    be.bind_text_oneway(vm.addLabel, wb::ios::ui::view_for(add));
    be.bind_text_oneway(vm.saveLabel, wb::ios::ui::view_for(save));
    be.bind_text_oneway(vm.deleteLabel, wb::ios::ui::view_for(del));
    be.bind_command(vm.addNote, wb::ios::ui::view_for(add));
    be.bind_command(vm.saveNote, wb::ios::ui::view_for(save));
    be.bind_command(vm.deleteSelected, wb::ios::ui::view_for(del));
}

}  // namespace wb::notes::iosview
