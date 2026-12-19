-- The same identity acts on both observed endpoints.
def identity : Frame V -> Frame V := fun (frame : Frame V) => frame
def endpoints : Path (Prod (Frame V) (Frame V)) (pair (identity past) (identity future)) (pair past future) := refl
