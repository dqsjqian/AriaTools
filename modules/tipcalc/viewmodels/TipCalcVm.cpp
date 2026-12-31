#include "viewmodels/TipCalcVm.h"

#include <cmath>

namespace wb::tipcalc {

TipCalcVm::TipCalcVm(std::shared_ptr<aria::i18n::LocaleContext> locale)
    : bill(238.0),
      tipPercent(15),
      people(2),
      tipAmount([this] { return bill.get() * tipPercent.get() / 100.0; }),
      total    ([this] { return bill.get() + tipAmount.get(); }),
      perPerson([this] {
          const int n = people.get();
          return n > 0 ? total.get() / n : 0.0;
      }),
      roundUp(
          [this] {
              aria::batch([this] {
                  bill       = std::ceil(bill.get());
                  tipPercent = ((tipPercent.get() + 4) / 5) * 5;
              });
          },
          [this] { return canRoundUp_(); }),
      texts_(std::move(locale), "tipcalc")
{
    // i18n text (auto-refresh on language change).
    texts_.text(title,         "title");
    texts_.text(desc,          "desc");
    texts_.text(billLabel,     "bill_label");
    texts_.text(tipLabel,      "tip_label");
    texts_.text(peopleLabel,   "people_label");
    texts_.text(tipAmountText, "tip_amount");
    texts_.text(totalText,     "total");
    texts_.text(perPersonText, "per_person");
    texts_.text(roundUpText,   "round_up");
}

bool TipCalcVm::canRoundUp_() const {
    const double b = bill.get();
    return (b != std::floor(b)) || (tipPercent.get() % 5 != 0);
}

}  // namespace wb::tipcalc