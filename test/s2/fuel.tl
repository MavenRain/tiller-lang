def twice : (I -> I) -> I -> I := fun (f : I -> I) => fun (x : I) => f (f x)
def costly : (I -> I) -> I -> I := fun (f : I -> I) => twice (twice (twice (twice (twice (twice (twice (twice (twice (twice (twice (twice f)))))))))))
