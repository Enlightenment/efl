/* The accessibility declarations that only the beta API may see.
 *
 * Included after the umbrella header by the consumers built without
 * EFL_BETA_API_SUPPORT. Declaring each name again as something else fails
 * to compile when the header already declared it, so a type or function
 * that becomes visible by accident is an error here. They are hidden
 * because the only members that use them are @beta.
 */
typedef int Efl_Access_Attribute;
typedef int Efl_Access_Text_Attribute;
typedef int Efl_Access_Text_Range;
typedef int Efl_Access_Text_Change_Info;
typedef int Efl_Access_Text_Clip_Type;
typedef int Efl_Access_Event_State_Changed_Data;
typedef int Efl_Access_Event_Geometry_Changed_Data;
typedef int Efl_Access_Event_Children_Changed_Data;

enum
{
   efl_access_attributes_list_free = 1,
   efl_access_attribute_free,
   elm_atspi_text_text_attribute_free,
   elm_atspi_text_text_range_free
};
