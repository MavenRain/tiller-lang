#ifndef TILLER_CUBICAL_H
#define TILLER_CUBICAL_H

#include "finite.h"

/* Shared by ordinary paths and the two legs of a twisted path. */
extern Value twisted, low, high, apex;
Term type_of(Kernel *k, Binding *env, Expr *e);
Term family(Kernel *k, Binding *env, Expr *e, Value *dimension);
System *cofibration(Kernel *k, Binding *env, Face *f);
Binding *on_face(Kernel *k, Binding *env, Assignment *face);
Term cubical_term(Kernel *k, Binding *env, Expr *e, Value *want);
Value *line(Kernel *k, Value *i, Value *v);
Value *leg(Kernel *k, Kind side, Value *i);
Value *swap_tw(Kernel *k, Value *path, Value *v);
Value *reduce_index(Kernel *k, Value *v);
Value *twist(Kernel *k, Value *left, Value *right, Value *middle);
Value *path_at(Kernel *k, Value *domain, Value *family, Value *a, Value *b);

/* Half-adjoint equivalences. Type formation for each field sees only its
 * predecessors. The same telescope drives checking and Kan operations. */
Value *equiv_type(Kernel *k, Value *a, Value *b, Value *level);
Value *equiv_value(Kernel *k, Value *type);
Value *equiv_field(Kernel *k, Value *equiv, EquivField field);
Value *expand_projection(Kernel *k, Value *v);
int same_induced_kan(Kernel *k, Value *induced, Value *kan);
Value *field_type(Kernel *k, Value *type, Value *equiv, EquivField field);
Value *identity_equiv(Kernel *k, Value *a, Value *level);
Value *path_equiv(Kernel *k, Value *family, Direction dir, Value *level);
Value *ua(Kernel *k, Value *type, Value *equiv);
Value *kan_equiv(Kernel *k, Value *type, Value *i, System *walls, Value *base, Direction dir);

/* Keep the charts around until after an introduction or elimination has
 * computed, including when a restriction makes one face unconditional. */
Value *chart(Kernel *k, Value *type, Value *value);
Value *glue_data(Kernel *k, Value *type, System *charts);
Value *glue_type(Value *data);
Value *glue(Kernel *k, Value *data, System *parts, Value *base);
Value *unglue(Kernel *k, Value *data, Value *v);
Value *restrict_glue(Kernel *k, Value *data, Assignment *env);
int glue_eta(Kernel *k, Value *intro, Value *v);
Value *kan_glue(Kernel *k, Value *data, Value *i, System *walls, Value *base, Direction dir);

/* A direction selects the open lid of a box. It never maps I to I. */
Value *origin(Direction dir);
Value *target(Direction dir);
Value *coerce(Kernel *k, Value *family, Value *base, Direction dir);
Value *hcomp(Kernel *k, Value *type, System *walls, Value *base, Direction dir);
Value *dependent_comp(Kernel *k, Value *family, System *walls, Value *base, Direction dir);
Value *filler(Kernel *k, Value *family, System *walls, Value *base, Direction dir);

#endif
