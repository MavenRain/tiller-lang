def test doubleCharge : Path DebitCount total ((make DebitCount debit) ((make DebitCount debit) (make DebitCount none))) := refl
