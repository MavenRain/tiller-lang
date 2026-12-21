def rotate : V -> V := fun (x : V) => tensor [V] {at x (coord [3] 1), at x (coord [3] 2), (fun (z : F) => z) (at x (coord [3] 0))}
