focus_widget_tree_bench = executable('focus_widget_tree_bench',
  'focus_widget_tree.c',
  dependencies: [elementary, ecore_input_evas],
)

benchmark('focus_widget_tree', focus_widget_tree_bench,
  args: ['5'],
  timeout: 60
)

item_container = executable('collection',
  'collection.c',
  c_args: ['-DEFL_BUILD'],
  dependencies: [elementary, ecore_input_evas, eio],
)

benchmark('item_container', item_container, timeout: 60)

position_manager_bench = executable('position_manager_bench',
  'position_manager.c',
  c_args: ['-DEFL_BETA_API_SUPPORT=1'],
  dependencies: [elementary, ecore_input_evas],
)

benchmark('position_manager', position_manager_bench, timeout: 120)
