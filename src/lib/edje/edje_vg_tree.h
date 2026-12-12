#ifndef EDJE_VG_TREE_H
#define EDJE_VG_TREE_H

#include "edje_private.h"

/*
 * Edje vector trees, private to edje.
 *
 * The data model (construction, free, lookup, validation, dup, overrides,
 * class walks and storage in an .edj) lives in edje_vg_model.c.  It only
 * needs Eina and Eet, and is compiled into libedje and into the tools that
 * write or copy trees (edje_cc, edje_pick), so that none of it has to be
 * exported.  The live vector part and the loading of the trees of a file
 * live in edje_vg_tree.c, in libedje only.
 *
 * String ownership:
 *
 *   The string fields of Edje_Vg_Tree, Edje_Vg_Node, Edje_Vg_Override and
 *   Edje_Vg_Color_Binding are `const char *` because they follow one of two
 *   ownership models, depending on how the tree was produced:
 *
 *     1. Decoded from an .edj file: strings point into the Eet dictionary
 *        of the file, which owns them.  These trees are freed with
 *        free_strings = EINA_FALSE.
 *
 *     2. Built by the parser, the dup helpers or the edit API: strings are
 *        stringshares.  These trees are freed with free_strings = EINA_TRUE.
 *
 *   A dup always uses eina_stringshare_add(), never eina_stringshare_ref():
 *   a dictionary string is not a stringshare.  Only the caller knows which
 *   model a tree follows, so every free path takes free_strings.  Working
 *   trees (lerp, color resolution, edit API setters) are dups, hence
 *   stringshare owned.
 */

/* A new, empty tree with a CONTAINER root. */
Edje_Vg_Tree *_edje_vg_tree_new(void);

/* A node of the given type with default property values: white color,
 * identity transform.  SHAPE nodes also get a white fill and stroke, no
 * stroke width, BUTT cap, MITER join and WINDING fill rule. */
Edje_Vg_Node *_edje_vg_node_new(Edje_Vg_Node_Type type);

/* Append child to the children_pending list of the CONTAINER parent.  Call
 * _edje_vg_tree_flatten once the tree is built to turn the pending lists
 * into inline arrays. */
void          _edje_vg_container_append(Edje_Vg_Node *parent, Edje_Vg_Node *child);

/* Turn the children_pending lists of the whole tree into inline arrays.
 * Returns EINA_FALSE on OOM: the parser treats it as a fatal error. */
Eina_Bool     _edje_vg_tree_flatten(Edje_Vg_Tree *t);

/* Free what n holds, not n itself, as it can be an element of an inline
 * array.  Safe to call with NULL. */
void          _edje_vg_node_free_fields(Edje_Vg_Node *n, Eina_Bool free_strings);

/* Free what n holds, then n.  Safe to call with NULL. */
void          _edje_vg_node_free(Edje_Vg_Node *n, Eina_Bool free_strings);

/* Free what t holds, not t itself.  Safe to call with NULL. */
void          _edje_vg_tree_free_fields(Edje_Vg_Tree *t, Eina_Bool free_strings);

/* Free a stringshare owned tree and t itself.  Safe to call with NULL. */
void          _edje_vg_tree_free(Edje_Vg_Tree *t);

/* The first node called name in depth first order, or NULL. */
Edje_Vg_Node *_edje_vg_tree_node_by_name(const Edje_Vg_Tree *t, const char *name);

/* Whether every named node of t has a unique name.  On the first collision,
 * returns EINA_FALSE and sets *dup_out, when dup_out is not NULL, to the
 * duplicate name, owned by the node. */
Eina_Bool     _edje_vg_tree_validate_unique_names(const Edje_Vg_Tree *t,
                                                  const char **dup_out);

/* Whether path only holds SVG path command letters and number characters.
 * An empty string is accepted, NULL is not.  The number of parameters of
 * each command is left to the renderer. */
Eina_Bool     _edje_vg_path_is_valid(const char *path);

/* A deep, stringshare owned copy of t, whichever model t follows. */
Edje_Vg_Tree *_edje_vg_tree_dup(const Edje_Vg_Tree *t);

/* Copy the fields of ovr that its field_mask selects onto the node of
 * working it targets.  Does nothing when no node of that name and type
 * exists: edje_cc rejects such overrides (VEC002). */
void          _edje_vg_tree_apply_override(Edje_Vg_Tree *working,
                                           const Edje_Vg_Override *ovr);

/* A deep, stringshare owned copy of src, or NULL on OOM or when src is
 * NULL. */
Edje_Vg_Override *_edje_vg_override_dup(const Edje_Vg_Override *src);

/* Free what ovr holds, then ovr.  Safe to call with NULL. */
void              _edje_vg_override_free(Edje_Vg_Override *ovr, Eina_Bool free_strings);

/* Called once per occurrence of a color class name: class_name is not NULL
 * nor empty, and is owned by the tree or the override. */
typedef void (*Edje_Vg_Class_Cb)(const char *class_name, void *data);

/* Call cb for every color class a binding of t names: node colors, shape
 * fill and stroke, gradient stops.  Duplicates are not filtered. */
void _edje_vg_tree_for_each_class_name(const Edje_Vg_Tree *t,
                                       Edje_Vg_Class_Cb cb,
                                       void *data);

/* Same for the fields an override list sets. */
void _edje_vg_overrides_for_each_class_name(const Eina_List *overrides,
                                            Edje_Vg_Class_Cb cb,
                                            void *data);

/* Write t as the tree idx of ef: its nodes and its paths, each in their key.
 * Valid only while edje is initialised (_edje_edd_init has been called). */
Eina_Bool     _edje_vg_tree_write(Eet_File *ef, unsigned int idx,
                                  const Edje_Vg_Tree *t, int compress);

/* Read the tree idx of ef, or NULL.  Its strings point into the Eet
 * dictionary of ef when it has one: free_strings tells how to free it on
 * error, as for _edje_vg_tree_free_fields. */
Edje_Vg_Tree *_edje_vg_tree_read(Eet_File *ef, unsigned int idx,
                                 Eina_Bool free_strings);

/* The tree a vector description is bound to, or NULL when it has none,
 * its reference is out of range or the tree is not loaded. */
static inline const Edje_Vg_Tree *
_edje_vg_desc_tree_get(const Edje_Vg_Directory *vd,
                       const Edje_Part_Description_Vector *desc)
{
   if ((!vd) || (!vd->trees) || (!desc->vg.tree_ref)) return NULL;
   if (desc->vg.tree_ref > vd->trees_count) return NULL;
   return vd->trees[desc->vg.tree_ref - 1];
}

/* Show desc_a, or the transition from desc_a to desc_b at pos when desc_b
 * is not NULL, in the part's Efl_VG object.  The live tree is built once
 * per description pair and then updated in place.  Returns EINA_FALSE when
 * desc_a has no usable tree. */
Eina_Bool _edje_vg_part_apply(const Edje *ed, Edje_Real_Part *ep,
                              const Edje_Part_Description_Vector *desc_a,
                              const Edje_Part_Description_Vector *desc_b,
                              double pos);

/* Release everything the part's slots and scratch buffer hold. */
void _edje_vg_part_free(Edje_Real_Part_Vector *rpv);

/* Drop what the vector parts of ed built from the trees and descriptions
 * they show, so that their next recalc uses the data as it is now. */
void _edje_vg_parts_invalidate(const Edje *ed);

/* Decode the trees the vector descriptions of edc are bound to, unless
 * they are loaded already.  They stay in edf until _edje_vg_file_trees_free.
 * A tree that can not be decoded is reported and left unloaded. */
void _edje_vg_collection_trees_load(Edje_File *edf,
                                    const Edje_Part_Collection *edc);

/* Decode every tree of edf.  Returns EINA_FALSE if one can not be decoded. */
Eina_Bool _edje_vg_file_trees_load(Edje_File *edf);

/* Free the trees of edf and its vector directory. */
void _edje_vg_file_trees_free(Edje_File *edf);

#endif /* EDJE_VG_TREE_H */
