-- Constant data, two tied leading components and a repeated contrast.
def Sample : Type := Fx [16, 11]
def State : Type := Tensor [4] Sample
def Decision : Type := quot (cell {negative, positive}) by Tags
def origin : State := tensor [State] {fx [Sample] 0, fx [Sample] 0, fx [Sample] 0, fx [Sample] 0}
def east : State := tensor [State] {fx [Sample] 2048, fx [Sample] 0, fx [Sample] 0, fx [Sample] 0}
def west : State := tensor [State] {fx [Sample] -2048, fx [Sample] 0, fx [Sample] 0, fx [Sample] 0}
def north : State := tensor [State] {fx [Sample] 0, fx [Sample] 2048, fx [Sample] 0, fx [Sample] 0}
def south : State := tensor [State] {fx [Sample] 0, fx [Sample] -2048, fx [Sample] 0, fx [Sample] 0}
def Reading : Type := quot (cocell {difference : State, principal : State, score : Sample, class : Decision}) by Depth 1
def flatDelta : State := meanDifference east east east east
def flatAxis : State := pca east east east east
def tiedClass : Decision := probe flatAxis east (fx [Sample] 0)
def test constantCloud : Path Reading (pack Reading {difference => flatDelta, principal => flatAxis, score => dot flatAxis east, class => tiedClass}) (pack Reading {difference => origin, principal => origin, score => fx [Sample] 0, class => make Decision negative}) := refl
def tiedAxis : State := pca east west north south
def test doubleRoot : Path State tiedAxis east := refl
def strong : State := tensor [State] {fx [Sample] 4096, fx [Sample] 0, fx [Sample] 0, fx [Sample] 0}
def mainAxis : State := pca east east west west
def test separation : Path Reading (pack Reading {difference => meanDifference east east west west, principal => mainAxis, score => dot mainAxis east, class => probe mainAxis east (fx [Sample] 0)}) (pack Reading {difference => strong, principal => east, score => fx [Sample] 2048, class => make Decision positive}) := refl
def test otherAxis : Path State (pca south north south north) north := refl
def test strict : (v : State) -> (x : State) -> Path Decision (probe v x (dot v x)) (make Decision negative) := fun (v : State) => fun (x : State) => refl
