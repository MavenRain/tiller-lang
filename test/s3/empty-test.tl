def Unit : Type := quot (cell {only}) by Tags
def Box : Type := quot (cocell {get : Unit}) by Depth 1
def bad : Box -> Unit := observe Box {}
