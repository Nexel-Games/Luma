# XGraph Node Implementation Status

Generated directly from `Luma_XGraph_Node_Registry.json` and the compiled `LumaXGraph` implementation.

## Summary

- **Total Expected Nodes:** 702
- **Total Registered Nodes:** 702
- **Total Editor-Ready Nodes:** 702
- **Total Runtime-Bound Nodes:** 321
- **Total Verified Nodes (tested end-to-end):** 46
- **Total API-Pending Nodes (missing backend):** 106
- **Total Failed Nodes:** 0

## Complete Node Table (702 Nodes)

| Node ID | Category | Status | Runtime Bound | Tested | Missing Dependencies |
|---|---|---|---|---|---|
| `xg.lifecycle_and_engine_events.begin_play` | Lifecycle and engine events | `verified` | Yes | Yes | — |
| `xg.lifecycle_and_engine_events.end_play` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.tick` | Lifecycle and engine events | `verified` | Yes | Yes | — |
| `xg.lifecycle_and_engine_events.fixed_tick` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.begin_overlap` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.end_overlap` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.hit` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.spawned_actor` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.destroyed_actor` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.possessed` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.unpossessed` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.world_ready` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.level_loaded` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.level_unloaded` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.component_activated` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.component_deactivated` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.application_focus_changed` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.game_pause_changed` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.custom_event` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.receive_dispatcher` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.interface_event` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.property_changed` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.lifecycle_and_engine_events.timer_fired` | Lifecycle and engine events | `runtime_bound` | Yes | No | — |
| `xg.flow_and_execution.branch` | Flow and execution | `verified` | Yes | Yes | — |
| `xg.flow_and_execution.sequence` | Flow and execution | `verified` | Yes | Yes | — |
| `xg.flow_and_execution.switch_integer` | Flow and execution | `runtime_bound` | Yes | No | — |
| `xg.flow_and_execution.switch_string` | Flow and execution | `runtime_bound` | Yes | No | — |
| `xg.flow_and_execution.switch_enum` | Flow and execution | `runtime_bound` | Yes | No | — |
| `xg.flow_and_execution.switch_gameplay_tag` | Flow and execution | `runtime_bound` | Yes | No | — |
| `xg.flow_and_execution.select` | Flow and execution | `runtime_bound` | Yes | No | — |
| `xg.flow_and_execution.select_bool` | Flow and execution | `runtime_bound` | Yes | No | — |
| `xg.flow_and_execution.for_loop` | Flow and execution | `runtime_bound` | Yes | No | — |
| `xg.flow_and_execution.for_each` | Flow and execution | `runtime_bound` | Yes | No | — |
| `xg.flow_and_execution.for_each_with_break` | Flow and execution | `runtime_bound` | Yes | No | — |
| `xg.flow_and_execution.while_loop` | Flow and execution | `runtime_bound` | Yes | No | — |
| `xg.flow_and_execution.do_once` | Flow and execution | `verified` | Yes | Yes | — |
| `xg.flow_and_execution.do_n` | Flow and execution | `runtime_bound` | Yes | No | — |
| `xg.flow_and_execution.gate` | Flow and execution | `runtime_bound` | Yes | No | — |
| `xg.flow_and_execution.flip_flop` | Flow and execution | `runtime_bound` | Yes | No | — |
| `xg.flow_and_execution.multi_gate` | Flow and execution | `runtime_bound` | Yes | No | — |
| `xg.flow_and_execution.once_per_frame` | Flow and execution | `runtime_bound` | Yes | No | — |
| `xg.flow_and_execution.is_valid_flow` | Flow and execution | `runtime_bound` | Yes | No | — |
| `xg.flow_and_execution.try_cast_flow` | Flow and execution | `runtime_bound` | Yes | No | — |
| `xg.flow_and_execution.early_return` | Flow and execution | `runtime_bound` | Yes | No | — |
| `xg.flow_and_execution.execution_barrier` | Flow and execution | `runtime_bound` | Yes | No | — |
| `xg.functions_macros_and_signals.function_entry` | Functions, macros and signals | `verified` | Yes | Yes | — |
| `xg.functions_macros_and_signals.function_return` | Functions, macros and signals | `verified` | Yes | Yes | — |
| `xg.functions_macros_and_signals.call_function` | Functions, macros and signals | `runtime_bound` | Yes | No | — |
| `xg.functions_macros_and_signals.pure_function_call` | Functions, macros and signals | `runtime_bound` | Yes | No | — |
| `xg.functions_macros_and_signals.macro_entry` | Functions, macros and signals | `runtime_bound` | Yes | No | — |
| `xg.functions_macros_and_signals.macro_exit` | Functions, macros and signals | `runtime_bound` | Yes | No | — |
| `xg.functions_macros_and_signals.call_macro` | Functions, macros and signals | `runtime_bound` | Yes | No | — |
| `xg.functions_macros_and_signals.collapsed_graph` | Functions, macros and signals | `runtime_bound` | Yes | No | — |
| `xg.functions_macros_and_signals.call_parent_function` | Functions, macros and signals | `runtime_bound` | Yes | No | — |
| `xg.functions_macros_and_signals.call_interface` | Functions, macros and signals | `runtime_bound` | Yes | No | — |
| `xg.functions_macros_and_signals.bind_dispatcher` | Functions, macros and signals | `runtime_bound` | Yes | No | — |
| `xg.functions_macros_and_signals.unbind_dispatcher` | Functions, macros and signals | `runtime_bound` | Yes | No | — |
| `xg.functions_macros_and_signals.broadcast_dispatcher` | Functions, macros and signals | `runtime_bound` | Yes | No | — |
| `xg.functions_macros_and_signals.make_delegate` | Functions, macros and signals | `runtime_bound` | Yes | No | — |
| `xg.functions_macros_and_signals.invoke_delegate` | Functions, macros and signals | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.get_variable` | Variables, literals and type operations | `verified` | Yes | Yes | — |
| `xg.variables_literals_and_type_operations.set_variable` | Variables, literals and type operations | `verified` | Yes | Yes | — |
| `xg.variables_literals_and_type_operations.get_class_default` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.literal_bool` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.literal_int` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.literal_float` | Variables, literals and type operations | `verified` | Yes | Yes | — |
| `xg.variables_literals_and_type_operations.literal_string` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.literal_name` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.literal_text` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.literal_vector2` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.literal_vector3` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.literal_vector4` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.literal_rotator` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.literal_quaternion` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.literal_transform` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.literal_color` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.literal_linear_color` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.literal_gameplay_tag` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.get_self` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.get_world` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.get_owner` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.get_object_class` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.is_valid` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.cast_object` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.implements_interface` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.class_is_child_of` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.make_optional` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.variables_literals_and_type_operations.unwrap_optional` | Variables, literals and type operations | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.boolean_and` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.boolean_or` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.boolean_not` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.boolean_xor` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.equal` | Boolean, comparison and conversions | `verified` | Yes | Yes | — |
| `xg.boolean_comparison_and_conversions.not_equal` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.less_than` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.less_equal` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.greater_than` | Boolean, comparison and conversions | `verified` | Yes | Yes | — |
| `xg.boolean_comparison_and_conversions.greater_equal` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.in_range` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.nearly_equal` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.clamp` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.convert_numeric` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.value_to_string` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.parse_number` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.string_to_name` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.name_to_string` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.string_to_text` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.text_to_string` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.enum_to_string` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.boolean_comparison_and_conversions.int_to_enum` | Boolean, comparison and conversions | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.add` | Scalar math and trigonometry | `verified` | Yes | Yes | — |
| `xg.scalar_math_and_trigonometry.subtract` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.multiply` | Scalar math and trigonometry | `verified` | Yes | Yes | — |
| `xg.scalar_math_and_trigonometry.divide` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.modulo` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.power` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.square_root` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.inverse_square_root` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.absolute` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.negate` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.sign` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.min` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.max` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.round` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.floor` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.ceil` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.truncate` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.fraction` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.lerp` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.inverse_lerp` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.remap_range` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.smoothstep` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.smootherstep` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.sin` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.cos` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.tan` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.asin` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.acos` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.atan` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.atan2` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.degrees_to_radians` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.radians_to_degrees` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.exp` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.log` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.log10` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.wrap` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.scalar_math_and_trigonometry.float_is_finite` | Scalar math and trigonometry | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.make_vector3` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.break_vector3` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.vector_add` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.vector_subtract` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.vector_scale` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.vector_divide` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.vector_dot` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.vector_cross` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.vector_length` | Vectors, rotations and transforms | `verified` | Yes | Yes | — |
| `xg.vectors_rotations_and_transforms.vector_length_squared` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.vector_distance` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.normalize_vector` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.vector_project` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.vector_reflect` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.vector_lerp` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.vector_rotate_axis` | Vectors, rotations and transforms | `editor_ready` | No | No | — |
| `xg.vectors_rotations_and_transforms.make_rotator` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.break_rotator` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.rotator_to_quaternion` | Vectors, rotations and transforms | `editor_ready` | No | No | — |
| `xg.vectors_rotations_and_transforms.quaternion_to_rotator` | Vectors, rotations and transforms | `editor_ready` | No | No | — |
| `xg.vectors_rotations_and_transforms.quaternion_multiply` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.quaternion_inverse` | Vectors, rotations and transforms | `editor_ready` | No | No | — |
| `xg.vectors_rotations_and_transforms.quaternion_slerp` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.look_rotation` | Vectors, rotations and transforms | `editor_ready` | No | No | — |
| `xg.vectors_rotations_and_transforms.make_transform` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.break_transform` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.compose_transforms` | Vectors, rotations and transforms | `editor_ready` | No | No | — |
| `xg.vectors_rotations_and_transforms.inverse_transform` | Vectors, rotations and transforms | `editor_ready` | No | No | — |
| `xg.vectors_rotations_and_transforms.transform_position` | Vectors, rotations and transforms | `runtime_bound` | Yes | No | — |
| `xg.vectors_rotations_and_transforms.transform_direction` | Vectors, rotations and transforms | `editor_ready` | No | No | — |
| `xg.vectors_rotations_and_transforms.inverse_transform_position` | Vectors, rotations and transforms | `editor_ready` | No | No | — |
| `xg.vectors_rotations_and_transforms.relative_transform` | Vectors, rotations and transforms | `editor_ready` | No | No | — |
| `xg.random_noise_curves_and_easing.random_integer` | Random, noise, curves and easing | `runtime_bound` | Yes | No | — |
| `xg.random_noise_curves_and_easing.random_float` | Random, noise, curves and easing | `runtime_bound` | Yes | No | — |
| `xg.random_noise_curves_and_easing.random_bool` | Random, noise, curves and easing | `runtime_bound` | Yes | No | — |
| `xg.random_noise_curves_and_easing.random_unit_vector` | Random, noise, curves and easing | `editor_ready` | No | No | — |
| `xg.random_noise_curves_and_easing.random_point_in_sphere` | Random, noise, curves and easing | `editor_ready` | No | No | — |
| `xg.random_noise_curves_and_easing.make_random_stream` | Random, noise, curves and easing | `runtime_bound` | Yes | No | — |
| `xg.random_noise_curves_and_easing.split_random_stream` | Random, noise, curves and easing | `runtime_bound` | Yes | No | — |
| `xg.random_noise_curves_and_easing.weighted_random_choice` | Random, noise, curves and easing | `editor_ready` | No | No | — |
| `xg.random_noise_curves_and_easing.perlin_noise_2d` | Random, noise, curves and easing | `editor_ready` | No | No | — |
| `xg.random_noise_curves_and_easing.simplex_noise_3d` | Random, noise, curves and easing | `editor_ready` | No | No | — |
| `xg.random_noise_curves_and_easing.voronoi_noise_2d` | Random, noise, curves and easing | `editor_ready` | No | No | — |
| `xg.random_noise_curves_and_easing.fractal_brownian_motion` | Random, noise, curves and easing | `editor_ready` | No | No | — |
| `xg.random_noise_curves_and_easing.sample_float_curve` | Random, noise, curves and easing | `editor_ready` | No | No | — |
| `xg.random_noise_curves_and_easing.sample_vector_curve` | Random, noise, curves and easing | `editor_ready` | No | No | — |
| `xg.random_noise_curves_and_easing.sample_gradient` | Random, noise, curves and easing | `editor_ready` | No | No | — |
| `xg.random_noise_curves_and_easing.ease` | Random, noise, curves and easing | `runtime_bound` | Yes | No | — |
| `xg.text_localization_and_formatting.append_strings` | Text, localization and formatting | `runtime_bound` | Yes | No | — |
| `xg.text_localization_and_formatting.join_strings` | Text, localization and formatting | `runtime_bound` | Yes | No | — |
| `xg.text_localization_and_formatting.string_length` | Text, localization and formatting | `runtime_bound` | Yes | No | — |
| `xg.text_localization_and_formatting.substring` | Text, localization and formatting | `runtime_bound` | Yes | No | — |
| `xg.text_localization_and_formatting.find_substring` | Text, localization and formatting | `runtime_bound` | Yes | No | — |
| `xg.text_localization_and_formatting.replace_substring` | Text, localization and formatting | `runtime_bound` | Yes | No | — |
| `xg.text_localization_and_formatting.split_string` | Text, localization and formatting | `runtime_bound` | Yes | No | — |
| `xg.text_localization_and_formatting.trim_string` | Text, localization and formatting | `runtime_bound` | Yes | No | — |
| `xg.text_localization_and_formatting.uppercase` | Text, localization and formatting | `runtime_bound` | Yes | No | — |
| `xg.text_localization_and_formatting.lowercase` | Text, localization and formatting | `runtime_bound` | Yes | No | — |
| `xg.text_localization_and_formatting.starts_with` | Text, localization and formatting | `runtime_bound` | Yes | No | — |
| `xg.text_localization_and_formatting.ends_with` | Text, localization and formatting | `runtime_bound` | Yes | No | — |
| `xg.text_localization_and_formatting.contains` | Text, localization and formatting | `runtime_bound` | Yes | No | — |
| `xg.text_localization_and_formatting.format_string` | Text, localization and formatting | `editor_ready` | No | No | — |
| `xg.text_localization_and_formatting.format_number` | Text, localization and formatting | `editor_ready` | No | No | — |
| `xg.text_localization_and_formatting.format_date_time` | Text, localization and formatting | `editor_ready` | No | No | — |
| `xg.text_localization_and_formatting.compare_strings` | Text, localization and formatting | `runtime_bound` | Yes | No | — |
| `xg.text_localization_and_formatting.hash_string` | Text, localization and formatting | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.make_array` | Arrays, sets, maps and structs | `verified` | Yes | Yes | — |
| `xg.arrays_sets_maps_and_structs.array_get` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.array_set` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.array_add` | Arrays, sets, maps and structs | `verified` | Yes | Yes | — |
| `xg.arrays_sets_maps_and_structs.array_insert` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.array_remove_at` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.array_remove_item` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.array_length` | Arrays, sets, maps and structs | `verified` | Yes | Yes | — |
| `xg.arrays_sets_maps_and_structs.array_is_empty` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.array_contains` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.array_find` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.array_clear` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.array_slice` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.array_reverse` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.array_sort` | Arrays, sets, maps and structs | `editor_ready` | No | No | — |
| `xg.arrays_sets_maps_and_structs.array_filter` | Arrays, sets, maps and structs | `editor_ready` | No | No | — |
| `xg.arrays_sets_maps_and_structs.array_map` | Arrays, sets, maps and structs | `editor_ready` | No | No | — |
| `xg.arrays_sets_maps_and_structs.array_reduce` | Arrays, sets, maps and structs | `editor_ready` | No | No | — |
| `xg.arrays_sets_maps_and_structs.make_set` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.set_add` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.set_remove` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.set_contains` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.set_union` | Arrays, sets, maps and structs | `editor_ready` | No | No | — |
| `xg.arrays_sets_maps_and_structs.set_intersection` | Arrays, sets, maps and structs | `editor_ready` | No | No | — |
| `xg.arrays_sets_maps_and_structs.make_map` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.map_get` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.map_set` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.map_remove` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.map_contains_key` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.map_keys` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.map_values` | Arrays, sets, maps and structs | `runtime_bound` | Yes | No | — |
| `xg.arrays_sets_maps_and_structs.make_struct` | Arrays, sets, maps and structs | `editor_ready` | No | No | — |
| `xg.arrays_sets_maps_and_structs.break_struct` | Arrays, sets, maps and structs | `editor_ready` | No | No | — |
| `xg.arrays_sets_maps_and_structs.set_struct_members` | Arrays, sets, maps and structs | `editor_ready` | No | No | — |
| `xg.arrays_sets_maps_and_structs.equal_struct` | Arrays, sets, maps and structs | `editor_ready` | No | No | — |
| `xg.time_timers_latent_tasks.delay` | Time, timers, latent tasks | `verified` | Yes | Yes | — |
| `xg.time_timers_latent_tasks.next_frame` | Time, timers, latent tasks | `runtime_bound` | Yes | No | — |
| `xg.time_timers_latent_tasks.set_timer` | Time, timers, latent tasks | `editor_ready` | No | No | — |
| `xg.time_timers_latent_tasks.clear_timer` | Time, timers, latent tasks | `editor_ready` | No | No | — |
| `xg.time_timers_latent_tasks.pause_timer` | Time, timers, latent tasks | `editor_ready` | No | No | — |
| `xg.time_timers_latent_tasks.resume_timer` | Time, timers, latent tasks | `editor_ready` | No | No | — |
| `xg.time_timers_latent_tasks.get_game_time` | Time, timers, latent tasks | `runtime_bound` | Yes | No | — |
| `xg.time_timers_latent_tasks.get_real_time` | Time, timers, latent tasks | `runtime_bound` | Yes | No | — |
| `xg.time_timers_latent_tasks.get_delta_time` | Time, timers, latent tasks | `runtime_bound` | Yes | No | — |
| `xg.time_timers_latent_tasks.get_time_dilation` | Time, timers, latent tasks | `runtime_bound` | Yes | No | — |
| `xg.time_timers_latent_tasks.set_global_time_dilation` | Time, timers, latent tasks | `runtime_bound` | Yes | No | — |
| `xg.time_timers_latent_tasks.timeline` | Time, timers, latent tasks | `editor_ready` | No | No | — |
| `xg.time_timers_latent_tasks.wait_until` | Time, timers, latent tasks | `editor_ready` | No | No | — |
| `xg.time_timers_latent_tasks.wait_for_event` | Time, timers, latent tasks | `editor_ready` | No | No | — |
| `xg.time_timers_latent_tasks.start_async_task` | Time, timers, latent tasks | `editor_ready` | No | No | — |
| `xg.time_timers_latent_tasks.await_task` | Time, timers, latent tasks | `editor_ready` | No | No | — |
| `xg.time_timers_latent_tasks.cancel_task` | Time, timers, latent tasks | `editor_ready` | No | No | — |
| `xg.time_timers_latent_tasks.parallel_tasks` | Time, timers, latent tasks | `editor_ready` | No | No | — |
| `xg.actors_objects_and_components.spawn_actor` | Actors, objects and components | `verified` | Yes | Yes | — |
| `xg.actors_objects_and_components.finish_deferred_spawn` | Actors, objects and components | `editor_ready` | No | No | — |
| `xg.actors_objects_and_components.destroy_actor` | Actors, objects and components | `runtime_bound` | Yes | No | — |
| `xg.actors_objects_and_components.get_actor_location` | Actors, objects and components | `runtime_bound` | Yes | No | — |
| `xg.actors_objects_and_components.set_actor_location` | Actors, objects and components | `verified` | Yes | Yes | — |
| `xg.actors_objects_and_components.get_actor_rotation` | Actors, objects and components | `runtime_bound` | Yes | No | — |
| `xg.actors_objects_and_components.set_actor_rotation` | Actors, objects and components | `verified` | Yes | Yes | — |
| `xg.actors_objects_and_components.get_actor_transform` | Actors, objects and components | `runtime_bound` | Yes | No | — |
| `xg.actors_objects_and_components.set_actor_transform` | Actors, objects and components | `runtime_bound` | Yes | No | — |
| `xg.actors_objects_and_components.add_actor_world_offset` | Actors, objects and components | `runtime_bound` | Yes | No | — |
| `xg.actors_objects_and_components.add_actor_local_rotation` | Actors, objects and components | `editor_ready` | No | No | — |
| `xg.actors_objects_and_components.attach_actor` | Actors, objects and components | `runtime_bound` | Yes | No | — |
| `xg.actors_objects_and_components.detach_actor` | Actors, objects and components | `runtime_bound` | Yes | No | — |
| `xg.actors_objects_and_components.set_owner` | Actors, objects and components | `editor_ready` | No | No | — |
| `xg.actors_objects_and_components.set_actor_hidden` | Actors, objects and components | `runtime_bound` | Yes | No | — |
| `xg.actors_objects_and_components.set_actor_enabled` | Actors, objects and components | `runtime_bound` | Yes | No | — |
| `xg.actors_objects_and_components.set_tick_enabled` | Actors, objects and components | `editor_ready` | No | No | — |
| `xg.actors_objects_and_components.get_component` | Actors, objects and components | `editor_ready` | No | No | — |
| `xg.actors_objects_and_components.get_components` | Actors, objects and components | `runtime_bound` | Yes | No | — |
| `xg.actors_objects_and_components.add_component` | Actors, objects and components | `editor_ready` | No | No | — |
| `xg.actors_objects_and_components.remove_component` | Actors, objects and components | `editor_ready` | No | No | — |
| `xg.actors_objects_and_components.activate_component` | Actors, objects and components | `editor_ready` | No | No | — |
| `xg.actors_objects_and_components.deactivate_component` | Actors, objects and components | `editor_ready` | No | No | — |
| `xg.actors_objects_and_components.get_component_transform` | Actors, objects and components | `editor_ready` | No | No | — |
| `xg.actors_objects_and_components.set_component_relative_transform` | Actors, objects and components | `editor_ready` | No | No | — |
| `xg.actors_objects_and_components.find_actors_of_class` | Actors, objects and components | `editor_ready` | No | No | — |
| `xg.actors_objects_and_components.find_actor_by_tag` | Actors, objects and components | `editor_ready` | No | No | — |
| `xg.input_action_events.input_action_started` | Input action events | `verified` | Yes | Yes | — |
| `xg.input_action_events.input_action_triggered` | Input action events | `verified` | Yes | Yes | — |
| `xg.input_action_events.input_action_ongoing` | Input action events | `runtime_bound` | Yes | No | — |
| `xg.input_action_events.input_action_completed` | Input action events | `verified` | Yes | Yes | — |
| `xg.input_action_events.input_action_canceled` | Input action events | `runtime_bound` | Yes | No | — |
| `xg.input_action_events.input_device_connected` | Input action events | `runtime_bound` | Yes | No | — |
| `xg.input_action_events.input_device_disconnected` | Input action events | `runtime_bound` | Yes | No | — |
| `xg.input_action_events.input_context_changed` | Input action events | `runtime_bound` | Yes | No | — |
| `xg.input_queries_and_configuration.get_action_value` | Input queries and configuration | `runtime_bound` | Yes | No | — |
| `xg.input_queries_and_configuration.is_action_down` | Input queries and configuration | `runtime_bound` | Yes | No | — |
| `xg.input_queries_and_configuration.get_action_held_duration` | Input queries and configuration | `runtime_bound` | Yes | No | — |
| `xg.input_queries_and_configuration.add_mapping_context` | Input queries and configuration | `runtime_bound` | Yes | No | — |
| `xg.input_queries_and_configuration.remove_mapping_context` | Input queries and configuration | `runtime_bound` | Yes | No | — |
| `xg.input_queries_and_configuration.enable_player_input` | Input queries and configuration | `runtime_bound` | Yes | No | — |
| `xg.input_queries_and_configuration.disable_player_input` | Input queries and configuration | `runtime_bound` | Yes | No | — |
| `xg.input_queries_and_configuration.set_input_mode` | Input queries and configuration | `runtime_bound` | Yes | No | — |
| `xg.input_queries_and_configuration.get_player_controller` | Input queries and configuration | `runtime_bound` | Yes | No | — |
| `xg.input_queries_and_configuration.get_local_player_index` | Input queries and configuration | `runtime_bound` | Yes | No | — |
| `xg.input_queries_and_configuration.set_cursor_visible` | Input queries and configuration | `runtime_bound` | Yes | No | — |
| `xg.input_queries_and_configuration.set_mouse_position` | Input queries and configuration | `runtime_bound` | Yes | No | — |
| `xg.input_queries_and_configuration.get_pointer_position` | Input queries and configuration | `runtime_bound` | Yes | No | — |
| `xg.input_queries_and_configuration.get_last_input_device` | Input queries and configuration | `editor_ready` | No | No | — |
| `xg.input_queries_and_configuration.start_action_rebinding` | Input queries and configuration | `editor_ready` | No | No | — |
| `xg.input_queries_and_configuration.cancel_rebinding` | Input queries and configuration | `editor_ready` | No | No | — |
| `xg.input_queries_and_configuration.save_input_bindings` | Input queries and configuration | `editor_ready` | No | No | — |
| `xg.character_movement_and_control.add_movement_input` | Character movement and control | `verified` | Yes | Yes | — |
| `xg.character_movement_and_control.jump` | Character movement and control | `verified` | Yes | Yes | — |
| `xg.character_movement_and_control.stop_jumping` | Character movement and control | `runtime_bound` | Yes | No | — |
| `xg.character_movement_and_control.crouch` | Character movement and control | `runtime_bound` | Yes | No | — |
| `xg.character_movement_and_control.uncrouch` | Character movement and control | `runtime_bound` | Yes | No | — |
| `xg.character_movement_and_control.launch_character` | Character movement and control | `runtime_bound` | Yes | No | — |
| `xg.character_movement_and_control.get_velocity` | Character movement and control | `verified` | Yes | Yes | — |
| `xg.character_movement_and_control.get_acceleration` | Character movement and control | `editor_ready` | No | No | — |
| `xg.character_movement_and_control.set_max_walk_speed` | Character movement and control | `verified` | Yes | Yes | — |
| `xg.character_movement_and_control.get_movement_mode` | Character movement and control | `editor_ready` | No | No | — |
| `xg.character_movement_and_control.set_movement_mode` | Character movement and control | `editor_ready` | No | No | — |
| `xg.character_movement_and_control.is_grounded` | Character movement and control | `runtime_bound` | Yes | No | — |
| `xg.character_movement_and_control.is_falling` | Character movement and control | `runtime_bound` | Yes | No | — |
| `xg.character_movement_and_control.get_control_rotation` | Character movement and control | `runtime_bound` | Yes | No | — |
| `xg.character_movement_and_control.add_controller_yaw` | Character movement and control | `verified` | Yes | Yes | — |
| `xg.character_movement_and_control.add_controller_pitch` | Character movement and control | `runtime_bound` | Yes | No | — |
| `xg.character_movement_and_control.possess_pawn` | Character movement and control | `runtime_bound` | Yes | No | — |
| `xg.character_movement_and_control.unpossess_pawn` | Character movement and control | `runtime_bound` | Yes | No | — |
| `xg.character_movement_and_control.set_view_target` | Character movement and control | `verified` | Yes | Yes | — |
| `xg.camera_and_projection.get_active_camera` | Camera and projection | `runtime_bound` | Yes | No | — |
| `xg.camera_and_projection.set_camera_fov` | Camera and projection | `verified` | Yes | Yes | — |
| `xg.camera_and_projection.get_camera_fov` | Camera and projection | `runtime_bound` | Yes | No | — |
| `xg.camera_and_projection.set_camera_projection` | Camera and projection | `runtime_bound` | Yes | No | — |
| `xg.camera_and_projection.set_camera_post_process` | Camera and projection | `editor_ready` | No | No | — |
| `xg.camera_and_projection.world_to_screen` | Camera and projection | `runtime_bound` | Yes | No | — |
| `xg.camera_and_projection.screen_to_world_ray` | Camera and projection | `runtime_bound` | Yes | No | — |
| `xg.camera_and_projection.get_camera_forward` | Camera and projection | `runtime_bound` | Yes | No | — |
| `xg.camera_and_projection.start_camera_shake` | Camera and projection | `editor_ready` | No | No | — |
| `xg.camera_and_projection.stop_camera_shake` | Camera and projection | `editor_ready` | No | No | — |
| `xg.camera_and_projection.blend_to_camera` | Camera and projection | `editor_ready` | No | No | — |
| `xg.camera_and_projection.set_spring_arm_length` | Camera and projection | `verified` | Yes | Yes | — |
| `xg.collision_tracing_and_queries.line_trace` | Collision tracing and queries | `runtime_bound` | Yes | No | — |
| `xg.collision_tracing_and_queries.multi_line_trace` | Collision tracing and queries | `editor_ready` | No | No | — |
| `xg.collision_tracing_and_queries.sphere_trace` | Collision tracing and queries | `editor_ready` | No | No | — |
| `xg.collision_tracing_and_queries.box_trace` | Collision tracing and queries | `editor_ready` | No | No | — |
| `xg.collision_tracing_and_queries.capsule_trace` | Collision tracing and queries | `editor_ready` | No | No | — |
| `xg.collision_tracing_and_queries.sphere_overlap` | Collision tracing and queries | `editor_ready` | No | No | — |
| `xg.collision_tracing_and_queries.box_overlap` | Collision tracing and queries | `editor_ready` | No | No | — |
| `xg.collision_tracing_and_queries.capsule_overlap` | Collision tracing and queries | `editor_ready` | No | No | — |
| `xg.collision_tracing_and_queries.closest_collision_point` | Collision tracing and queries | `editor_ready` | No | No | — |
| `xg.collision_tracing_and_queries.break_hit_result` | Collision tracing and queries | `runtime_bound` | Yes | No | — |
| `xg.collision_tracing_and_queries.set_collision_enabled` | Collision tracing and queries | `editor_ready` | No | No | — |
| `xg.collision_tracing_and_queries.set_collision_response` | Collision tracing and queries | `editor_ready` | No | No | — |
| `xg.collision_tracing_and_queries.ignore_actor_while_moving` | Collision tracing and queries | `editor_ready` | No | No | — |
| `xg.collision_tracing_and_queries.get_overlapping_actors` | Collision tracing and queries | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.set_simulate_physics` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.get_simulate_physics` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.add_force` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.add_force_at_location` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.add_impulse` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.add_impulse_at_location` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.add_torque` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.set_linear_velocity` | CRXSH physics and constraints | `runtime_bound` | Yes | No | — |
| `xg.crxsh_physics_and_constraints.get_linear_velocity` | CRXSH physics and constraints | `runtime_bound` | Yes | No | — |
| `xg.crxsh_physics_and_constraints.set_angular_velocity` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.get_angular_velocity` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.set_gravity_enabled` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.set_gravity_scale` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.set_mass` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.get_mass` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.set_linear_damping` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.set_angular_damping` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.wake_body` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.sleep_body` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.get_physical_material` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.create_constraint` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.set_constraint_limits` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.break_constraint` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.apply_radial_force` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.crxsh_physics_and_constraints.get_body_contacts` | CRXSH physics and constraints | `editor_ready` | No | No | — |
| `xg.animation_runtime_and_skeleton.play_animation` | Animation runtime and skeleton | `runtime_bound` | Yes | No | — |
| `xg.animation_runtime_and_skeleton.stop_animation` | Animation runtime and skeleton | `runtime_bound` | Yes | No | — |
| `xg.animation_runtime_and_skeleton.play_montage` | Animation runtime and skeleton | `editor_ready` | No | No | — |
| `xg.animation_runtime_and_skeleton.stop_montage` | Animation runtime and skeleton | `editor_ready` | No | No | — |
| `xg.animation_runtime_and_skeleton.jump_montage_section` | Animation runtime and skeleton | `editor_ready` | No | No | — |
| `xg.animation_runtime_and_skeleton.get_animation_instance` | Animation runtime and skeleton | `editor_ready` | No | No | — |
| `xg.animation_runtime_and_skeleton.set_animation_parameter` | Animation runtime and skeleton | `verified` | Yes | Yes | — |
| `xg.animation_runtime_and_skeleton.get_animation_parameter` | Animation runtime and skeleton | `runtime_bound` | Yes | No | — |
| `xg.animation_runtime_and_skeleton.set_skeletal_mesh` | Animation runtime and skeleton | `editor_ready` | No | No | — |
| `xg.animation_runtime_and_skeleton.get_bone_transform` | Animation runtime and skeleton | `editor_ready` | No | No | — |
| `xg.animation_runtime_and_skeleton.set_bone_transform` | Animation runtime and skeleton | `editor_ready` | No | No | — |
| `xg.animation_runtime_and_skeleton.get_socket_transform` | Animation runtime and skeleton | `editor_ready` | No | No | — |
| `xg.animation_runtime_and_skeleton.attach_to_socket` | Animation runtime and skeleton | `runtime_bound` | Yes | No | — |
| `xg.animation_runtime_and_skeleton.set_morph_target` | Animation runtime and skeleton | `editor_ready` | No | No | — |
| `xg.animation_runtime_and_skeleton.get_animation_curve_value` | Animation runtime and skeleton | `editor_ready` | No | No | — |
| `xg.animation_runtime_and_skeleton.set_root_motion_enabled` | Animation runtime and skeleton | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.animation_graph_entry` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.output_pose` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.sequence_player` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.blend_poses_by_bool` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.blend_poses_by_int` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.blend_poses_by_enum` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.layered_blend_per_bone` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.additive_blend` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.blend_space_player` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.aim_offset` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.state_machine` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.state_entry` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.state` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.state_transition` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.any_state` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.save_cached_pose` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.use_cached_pose` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.two_bone_ik` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.fabrik_ik` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.look_at_bone` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.modify_bone` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.copy_bone` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.spring_bone` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.capture_pose_snapshot` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.animation_pose_graph_and_states.apply_pose_snapshot` | Animation pose graph and states | `editor_ready` | No | No | — |
| `xg.ai_controllers_behavior_and_perception.run_behavior_tree` | AI controllers, behavior and perception | `api_pending` | No | No | LumaAI |
| `xg.ai_controllers_behavior_and_perception.stop_behavior_tree` | AI controllers, behavior and perception | `api_pending` | No | No | LumaAI |
| `xg.ai_controllers_behavior_and_perception.get_blackboard_value` | AI controllers, behavior and perception | `api_pending` | No | No | LumaAI |
| `xg.ai_controllers_behavior_and_perception.set_blackboard_value` | AI controllers, behavior and perception | `api_pending` | No | No | LumaAI |
| `xg.ai_controllers_behavior_and_perception.clear_blackboard_value` | AI controllers, behavior and perception | `api_pending` | No | No | LumaAI |
| `xg.ai_controllers_behavior_and_perception.ai_move_to` | AI controllers, behavior and perception | `api_pending` | No | No | LumaAI |
| `xg.ai_controllers_behavior_and_perception.stop_ai_movement` | AI controllers, behavior and perception | `api_pending` | No | No | LumaAI |
| `xg.ai_controllers_behavior_and_perception.set_ai_focus` | AI controllers, behavior and perception | `api_pending` | No | No | LumaAI |
| `xg.ai_controllers_behavior_and_perception.clear_ai_focus` | AI controllers, behavior and perception | `api_pending` | No | No | LumaAI |
| `xg.ai_controllers_behavior_and_perception.get_perceived_actors` | AI controllers, behavior and perception | `api_pending` | No | No | LumaAI |
| `xg.ai_controllers_behavior_and_perception.register_ai_stimulus` | AI controllers, behavior and perception | `api_pending` | No | No | LumaAI |
| `xg.ai_controllers_behavior_and_perception.set_ai_team` | AI controllers, behavior and perception | `api_pending` | No | No | LumaAI |
| `xg.ai_controllers_behavior_and_perception.get_ai_attitude` | AI controllers, behavior and perception | `api_pending` | No | No | LumaAI |
| `xg.ai_controllers_behavior_and_perception.run_environment_query` | AI controllers, behavior and perception | `api_pending` | No | No | LumaAI |
| `xg.navigation_and_paths.find_nav_path` | Navigation and paths | `api_pending` | No | No | LumaNavigation |
| `xg.navigation_and_paths.random_reachable_point` | Navigation and paths | `api_pending` | No | No | LumaNavigation |
| `xg.navigation_and_paths.project_to_navigation` | Navigation and paths | `api_pending` | No | No | LumaNavigation |
| `xg.navigation_and_paths.get_path_length` | Navigation and paths | `api_pending` | No | No | LumaNavigation |
| `xg.navigation_and_paths.get_path_points` | Navigation and paths | `api_pending` | No | No | LumaNavigation |
| `xg.navigation_and_paths.is_reachable` | Navigation and paths | `api_pending` | No | No | LumaNavigation |
| `xg.navigation_and_paths.set_area_cost` | Navigation and paths | `api_pending` | No | No | LumaNavigation |
| `xg.navigation_and_paths.request_nav_rebuild` | Navigation and paths | `api_pending` | No | No | LumaNavigation |
| `xg.audio_and_mixing.play_sound_2d` | Audio and mixing | `editor_ready` | No | No | — |
| `xg.audio_and_mixing.play_sound_at_location` | Audio and mixing | `editor_ready` | No | No | — |
| `xg.audio_and_mixing.spawn_audio_component` | Audio and mixing | `editor_ready` | No | No | — |
| `xg.audio_and_mixing.stop_sound` | Audio and mixing | `editor_ready` | No | No | — |
| `xg.audio_and_mixing.pause_sound` | Audio and mixing | `editor_ready` | No | No | — |
| `xg.audio_and_mixing.resume_sound` | Audio and mixing | `editor_ready` | No | No | — |
| `xg.audio_and_mixing.set_volume` | Audio and mixing | `editor_ready` | No | No | — |
| `xg.audio_and_mixing.set_pitch` | Audio and mixing | `editor_ready` | No | No | — |
| `xg.audio_and_mixing.set_sound_parameter` | Audio and mixing | `editor_ready` | No | No | — |
| `xg.audio_and_mixing.get_playback_time` | Audio and mixing | `editor_ready` | No | No | — |
| `xg.audio_and_mixing.set_bus_volume` | Audio and mixing | `editor_ready` | No | No | — |
| `xg.audio_and_mixing.push_mix_snapshot` | Audio and mixing | `editor_ready` | No | No | — |
| `xg.audio_and_mixing.pop_mix_snapshot` | Audio and mixing | `editor_ready` | No | No | — |
| `xg.audio_and_mixing.set_audio_listener` | Audio and mixing | `editor_ready` | No | No | — |
| `xg.audio_and_mixing.play_dialogue` | Audio and mixing | `editor_ready` | No | No | — |
| `xg.materials_meshes_and_rendering.create_dynamic_material` | Materials, meshes and rendering | `editor_ready` | No | No | — |
| `xg.materials_meshes_and_rendering.set_material` | Materials, meshes and rendering | `runtime_bound` | Yes | No | — |
| `xg.materials_meshes_and_rendering.get_material` | Materials, meshes and rendering | `runtime_bound` | Yes | No | — |
| `xg.materials_meshes_and_rendering.set_scalar_material_parameter` | Materials, meshes and rendering | `editor_ready` | No | No | — |
| `xg.materials_meshes_and_rendering.set_vector_material_parameter` | Materials, meshes and rendering | `editor_ready` | No | No | — |
| `xg.materials_meshes_and_rendering.set_texture_material_parameter` | Materials, meshes and rendering | `editor_ready` | No | No | — |
| `xg.materials_meshes_and_rendering.get_scalar_material_parameter` | Materials, meshes and rendering | `editor_ready` | No | No | — |
| `xg.materials_meshes_and_rendering.set_mesh_visibility` | Materials, meshes and rendering | `editor_ready` | No | No | — |
| `xg.materials_meshes_and_rendering.set_cast_shadow` | Materials, meshes and rendering | `editor_ready` | No | No | — |
| `xg.materials_meshes_and_rendering.set_custom_depth` | Materials, meshes and rendering | `editor_ready` | No | No | — |
| `xg.materials_meshes_and_rendering.set_mesh_lod_bias` | Materials, meshes and rendering | `editor_ready` | No | No | — |
| `xg.materials_meshes_and_rendering.set_static_mesh` | Materials, meshes and rendering | `runtime_bound` | Yes | No | — |
| `xg.materials_meshes_and_rendering.add_mesh_instance` | Materials, meshes and rendering | `editor_ready` | No | No | — |
| `xg.materials_meshes_and_rendering.remove_mesh_instance` | Materials, meshes and rendering | `editor_ready` | No | No | — |
| `xg.materials_meshes_and_rendering.set_mesh_instance_transform` | Materials, meshes and rendering | `editor_ready` | No | No | — |
| `xg.materials_meshes_and_rendering.set_custom_primitive_data` | Materials, meshes and rendering | `editor_ready` | No | No | — |
| `xg.materials_meshes_and_rendering.create_render_target` | Materials, meshes and rendering | `editor_ready` | No | No | — |
| `xg.materials_meshes_and_rendering.clear_render_target` | Materials, meshes and rendering | `editor_ready` | No | No | — |
| `xg.materials_meshes_and_rendering.capture_scene` | Materials, meshes and rendering | `editor_ready` | No | No | — |
| `xg.lighting_and_lumenite_gi.set_light_intensity` | Lighting and Lumenite GI | `runtime_bound` | Yes | No | LumeniteGI |
| `xg.lighting_and_lumenite_gi.set_light_color` | Lighting and Lumenite GI | `runtime_bound` | Yes | No | LumeniteGI |
| `xg.lighting_and_lumenite_gi.set_light_temperature` | Lighting and Lumenite GI | `api_pending` | No | No | LumeniteGI |
| `xg.lighting_and_lumenite_gi.set_light_radius` | Lighting and Lumenite GI | `runtime_bound` | Yes | No | LumeniteGI |
| `xg.lighting_and_lumenite_gi.set_light_cast_shadows` | Lighting and Lumenite GI | `runtime_bound` | Yes | No | LumeniteGI |
| `xg.lighting_and_lumenite_gi.set_skylight_intensity` | Lighting and Lumenite GI | `api_pending` | No | No | LumeniteGI |
| `xg.lighting_and_lumenite_gi.recapture_skylight` | Lighting and Lumenite GI | `api_pending` | No | No | LumeniteGI |
| `xg.lighting_and_lumenite_gi.set_exposure_compensation` | Lighting and Lumenite GI | `api_pending` | No | No | LumeniteGI |
| `xg.lighting_and_lumenite_gi.set_lumenite_quality` | Lighting and Lumenite GI | `api_pending` | No | No | LumeniteGI |
| `xg.lighting_and_lumenite_gi.enable_lumenite_gi` | Lighting and Lumenite GI | `api_pending` | No | No | LumeniteGI |
| `xg.lighting_and_lumenite_gi.enable_lumenite_reflections` | Lighting and Lumenite GI | `api_pending` | No | No | LumeniteGI |
| `xg.lighting_and_lumenite_gi.invalidate_gi_region` | Lighting and Lumenite GI | `api_pending` | No | No | LumeniteGI |
| `xg.lighting_and_lumenite_gi.get_lighting_quality` | Lighting and Lumenite GI | `api_pending` | No | No | LumeniteGI |
| `xg.luma_vfx_runtime_particle_control.spawn_vfx_at_location` | Luma VFX runtime particle control | `api_pending` | No | No | LumaVFX |
| `xg.luma_vfx_runtime_particle_control.spawn_vfx_attached` | Luma VFX runtime particle control | `api_pending` | No | No | LumaVFX |
| `xg.luma_vfx_runtime_particle_control.activate_vfx` | Luma VFX runtime particle control | `api_pending` | No | No | LumaVFX |
| `xg.luma_vfx_runtime_particle_control.deactivate_vfx` | Luma VFX runtime particle control | `api_pending` | No | No | LumaVFX |
| `xg.luma_vfx_runtime_particle_control.destroy_vfx` | Luma VFX runtime particle control | `api_pending` | No | No | LumaVFX |
| `xg.luma_vfx_runtime_particle_control.set_vfx_float` | Luma VFX runtime particle control | `api_pending` | No | No | LumaVFX |
| `xg.luma_vfx_runtime_particle_control.set_vfx_vector` | Luma VFX runtime particle control | `api_pending` | No | No | LumaVFX |
| `xg.luma_vfx_runtime_particle_control.set_vfx_color` | Luma VFX runtime particle control | `api_pending` | No | No | LumaVFX |
| `xg.luma_vfx_runtime_particle_control.set_vfx_actor` | Luma VFX runtime particle control | `api_pending` | No | No | LumaVFX |
| `xg.luma_vfx_runtime_particle_control.set_vfx_texture` | Luma VFX runtime particle control | `api_pending` | No | No | LumaVFX |
| `xg.luma_vfx_runtime_particle_control.set_vfx_spawn_rate` | Luma VFX runtime particle control | `api_pending` | No | No | LumaVFX |
| `xg.luma_vfx_runtime_particle_control.spawn_vfx_burst` | Luma VFX runtime particle control | `api_pending` | No | No | LumaVFX |
| `xg.luma_vfx_runtime_particle_control.get_vfx_bounds` | Luma VFX runtime particle control | `api_pending` | No | No | LumaVFX |
| `xg.luma_vfx_runtime_particle_control.get_vfx_particle_count` | Luma VFX runtime particle control | `api_pending` | No | No | LumaVFX |
| `xg.luma_vfx_runtime_particle_control.set_vfx_visibility` | Luma VFX runtime particle control | `api_pending` | No | No | LumaVFX |
| `xg.luma_vfx_runtime_particle_control.send_vfx_event` | Luma VFX runtime particle control | `api_pending` | No | No | LumaVFX |
| `xg.canvas_ui_widget_operations.create_widget` | Canvas UI widget operations | `editor_ready` | No | No | — |
| `xg.canvas_ui_widget_operations.add_widget_to_viewport` | Canvas UI widget operations | `editor_ready` | No | No | — |
| `xg.canvas_ui_widget_operations.remove_widget` | Canvas UI widget operations | `editor_ready` | No | No | — |
| `xg.canvas_ui_widget_operations.set_widget_visibility` | Canvas UI widget operations | `editor_ready` | No | No | — |
| `xg.canvas_ui_widget_operations.set_widget_text` | Canvas UI widget operations | `editor_ready` | No | No | — |
| `xg.canvas_ui_widget_operations.set_widget_image` | Canvas UI widget operations | `editor_ready` | No | No | — |
| `xg.canvas_ui_widget_operations.set_widget_progress` | Canvas UI widget operations | `editor_ready` | No | No | — |
| `xg.canvas_ui_widget_operations.set_widget_enabled` | Canvas UI widget operations | `editor_ready` | No | No | — |
| `xg.canvas_ui_widget_operations.focus_widget` | Canvas UI widget operations | `editor_ready` | No | No | — |
| `xg.canvas_ui_widget_operations.set_widget_position` | Canvas UI widget operations | `editor_ready` | No | No | — |
| `xg.canvas_ui_widget_operations.set_widget_size` | Canvas UI widget operations | `editor_ready` | No | No | — |
| `xg.canvas_ui_widget_operations.play_widget_animation` | Canvas UI widget operations | `editor_ready` | No | No | — |
| `xg.canvas_ui_widget_operations.stop_widget_animation` | Canvas UI widget operations | `editor_ready` | No | No | — |
| `xg.canvas_ui_widget_operations.bind_widget_property` | Canvas UI widget operations | `editor_ready` | No | No | — |
| `xg.canvas_ui_widget_operations.unbind_widget_property` | Canvas UI widget operations | `editor_ready` | No | No | — |
| `xg.canvas_ui_widget_operations.show_tooltip` | Canvas UI widget operations | `editor_ready` | No | No | — |
| `xg.canvas_ui_callbacks.on_widget_construct` | Canvas UI callbacks | `editor_ready` | No | No | — |
| `xg.canvas_ui_callbacks.on_widget_destruct` | Canvas UI callbacks | `editor_ready` | No | No | — |
| `xg.canvas_ui_callbacks.on_button_clicked` | Canvas UI callbacks | `editor_ready` | No | No | — |
| `xg.canvas_ui_callbacks.on_button_pressed` | Canvas UI callbacks | `editor_ready` | No | No | — |
| `xg.canvas_ui_callbacks.on_button_released` | Canvas UI callbacks | `editor_ready` | No | No | — |
| `xg.canvas_ui_callbacks.on_text_changed` | Canvas UI callbacks | `editor_ready` | No | No | — |
| `xg.canvas_ui_callbacks.on_text_committed` | Canvas UI callbacks | `editor_ready` | No | No | — |
| `xg.canvas_ui_callbacks.on_slider_changed` | Canvas UI callbacks | `editor_ready` | No | No | — |
| `xg.canvas_ui_callbacks.on_checkbox_changed` | Canvas UI callbacks | `editor_ready` | No | No | — |
| `xg.canvas_ui_callbacks.on_selection_changed` | Canvas UI callbacks | `editor_ready` | No | No | — |
| `xg.canvas_ui_callbacks.on_widget_focus_changed` | Canvas UI callbacks | `editor_ready` | No | No | — |
| `xg.canvas_ui_callbacks.on_widget_drag_drop` | Canvas UI callbacks | `editor_ready` | No | No | — |
| `xg.networking_replication_and_rpc.has_authority` | Networking, replication and RPC | `api_pending` | No | No | LumaNetworking |
| `xg.networking_replication_and_rpc.is_locally_controlled` | Networking, replication and RPC | `api_pending` | No | No | LumaNetworking |
| `xg.networking_replication_and_rpc.get_network_role` | Networking, replication and RPC | `api_pending` | No | No | LumaNetworking |
| `xg.networking_replication_and_rpc.get_owning_connection` | Networking, replication and RPC | `api_pending` | No | No | LumaNetworking |
| `xg.networking_replication_and_rpc.call_server_rpc` | Networking, replication and RPC | `api_pending` | No | No | LumaNetworking |
| `xg.networking_replication_and_rpc.call_client_rpc` | Networking, replication and RPC | `api_pending` | No | No | LumaNetworking |
| `xg.networking_replication_and_rpc.call_multicast_rpc` | Networking, replication and RPC | `api_pending` | No | No | LumaNetworking |
| `xg.networking_replication_and_rpc.set_actor_replicates` | Networking, replication and RPC | `api_pending` | No | No | LumaNetworking |
| `xg.networking_replication_and_rpc.set_replicate_movement` | Networking, replication and RPC | `api_pending` | No | No | LumaNetworking |
| `xg.networking_replication_and_rpc.set_owner_relevancy` | Networking, replication and RPC | `api_pending` | No | No | LumaNetworking |
| `xg.networking_replication_and_rpc.force_net_update` | Networking, replication and RPC | `api_pending` | No | No | LumaNetworking |
| `xg.networking_replication_and_rpc.mark_property_dirty` | Networking, replication and RPC | `api_pending` | No | No | LumaNetworking |
| `xg.networking_replication_and_rpc.serialize_network_struct` | Networking, replication and RPC | `api_pending` | No | No | LumaNetworking |
| `xg.networking_replication_and_rpc.deserialize_network_struct` | Networking, replication and RPC | `api_pending` | No | No | LumaNetworking |
| `xg.networking_replication_and_rpc.get_ping` | Networking, replication and RPC | `api_pending` | No | No | LumaNetworking |
| `xg.networking_replication_and_rpc.get_connection_state` | Networking, replication and RPC | `api_pending` | No | No | LumaNetworking |
| `xg.network_events.on_replicated_property` | Network events | `api_pending` | No | No | LumaNetworking |
| `xg.network_events.on_player_connected` | Network events | `api_pending` | No | No | LumaNetworking |
| `xg.network_events.on_player_disconnected` | Network events | `api_pending` | No | No | LumaNetworking |
| `xg.network_events.on_network_role_changed` | Network events | `api_pending` | No | No | LumaNetworking |
| `xg.network_events.on_connection_lost` | Network events | `api_pending` | No | No | LumaNetworking |
| `xg.save_games_persistence_and_settings.create_save_game` | Save games, persistence and settings | `api_pending` | No | No | LumaSaveGame |
| `xg.save_games_persistence_and_settings.save_game_to_slot` | Save games, persistence and settings | `api_pending` | No | No | LumaSaveGame |
| `xg.save_games_persistence_and_settings.load_game_from_slot` | Save games, persistence and settings | `api_pending` | No | No | LumaSaveGame |
| `xg.save_games_persistence_and_settings.does_save_exist` | Save games, persistence and settings | `api_pending` | No | No | LumaSaveGame |
| `xg.save_games_persistence_and_settings.delete_save_slot` | Save games, persistence and settings | `api_pending` | No | No | LumaSaveGame |
| `xg.save_games_persistence_and_settings.list_save_slots` | Save games, persistence and settings | `api_pending` | No | No | LumaSaveGame |
| `xg.save_games_persistence_and_settings.get_save_field` | Save games, persistence and settings | `api_pending` | No | No | LumaSaveGame |
| `xg.save_games_persistence_and_settings.set_save_field` | Save games, persistence and settings | `api_pending` | No | No | LumaSaveGame |
| `xg.save_games_persistence_and_settings.get_user_setting` | Save games, persistence and settings | `api_pending` | No | No | LumaSaveGame |
| `xg.save_games_persistence_and_settings.set_user_setting` | Save games, persistence and settings | `api_pending` | No | No | LumaSaveGame |
| `xg.save_games_persistence_and_settings.apply_user_settings` | Save games, persistence and settings | `api_pending` | No | No | LumaSaveGame |
| `xg.asset_loading_and_data_sources.load_asset_sync` | Asset loading and data sources | `runtime_bound` | Yes | No | — |
| `xg.asset_loading_and_data_sources.load_asset_async` | Asset loading and data sources | `editor_ready` | No | No | — |
| `xg.asset_loading_and_data_sources.unload_asset` | Asset loading and data sources | `editor_ready` | No | No | — |
| `xg.asset_loading_and_data_sources.preload_bundle` | Asset loading and data sources | `editor_ready` | No | No | — |
| `xg.asset_loading_and_data_sources.get_asset_metadata` | Asset loading and data sources | `editor_ready` | No | No | — |
| `xg.asset_loading_and_data_sources.get_data_table_row` | Asset loading and data sources | `editor_ready` | No | No | — |
| `xg.asset_loading_and_data_sources.get_data_row_names` | Asset loading and data sources | `editor_ready` | No | No | — |
| `xg.asset_loading_and_data_sources.sample_data_curve` | Asset loading and data sources | `editor_ready` | No | No | — |
| `xg.asset_loading_and_data_sources.load_localization_table` | Asset loading and data sources | `editor_ready` | No | No | — |
| `xg.asset_loading_and_data_sources.get_data_asset_field` | Asset loading and data sources | `editor_ready` | No | No | — |
| `xg.gameplay_framework_and_gameplay_tags.get_game_instance` | Gameplay framework and gameplay tags | `editor_ready` | No | No | — |
| `xg.gameplay_framework_and_gameplay_tags.get_game_mode` | Gameplay framework and gameplay tags | `editor_ready` | No | No | — |
| `xg.gameplay_framework_and_gameplay_tags.get_game_state` | Gameplay framework and gameplay tags | `editor_ready` | No | No | — |
| `xg.gameplay_framework_and_gameplay_tags.get_player_state` | Gameplay framework and gameplay tags | `editor_ready` | No | No | — |
| `xg.gameplay_framework_and_gameplay_tags.get_player_pawn` | Gameplay framework and gameplay tags | `editor_ready` | No | No | — |
| `xg.gameplay_framework_and_gameplay_tags.get_all_controllers` | Gameplay framework and gameplay tags | `editor_ready` | No | No | — |
| `xg.gameplay_framework_and_gameplay_tags.add_gameplay_tag` | Gameplay framework and gameplay tags | `editor_ready` | No | No | — |
| `xg.gameplay_framework_and_gameplay_tags.remove_gameplay_tag` | Gameplay framework and gameplay tags | `editor_ready` | No | No | — |
| `xg.gameplay_framework_and_gameplay_tags.has_gameplay_tag` | Gameplay framework and gameplay tags | `editor_ready` | No | No | — |
| `xg.gameplay_framework_and_gameplay_tags.has_all_tags` | Gameplay framework and gameplay tags | `editor_ready` | No | No | — |
| `xg.gameplay_framework_and_gameplay_tags.has_any_tags` | Gameplay framework and gameplay tags | `editor_ready` | No | No | — |
| `xg.gameplay_framework_and_gameplay_tags.query_tags` | Gameplay framework and gameplay tags | `editor_ready` | No | No | — |
| `xg.gameplay_framework_and_gameplay_tags.apply_gameplay_effect` | Gameplay framework and gameplay tags | `editor_ready` | No | No | — |
| `xg.gameplay_framework_and_gameplay_tags.remove_gameplay_effect` | Gameplay framework and gameplay tags | `editor_ready` | No | No | — |
| `xg.gameplay_framework_and_gameplay_tags.activate_ability` | Gameplay framework and gameplay tags | `editor_ready` | No | No | — |
| `xg.gameplay_framework_and_gameplay_tags.cancel_ability` | Gameplay framework and gameplay tags | `editor_ready` | No | No | — |
| `xg.world_level_and_environment.open_level` | World, level and environment | `editor_ready` | No | No | — |
| `xg.world_level_and_environment.load_stream_level` | World, level and environment | `editor_ready` | No | No | — |
| `xg.world_level_and_environment.unload_stream_level` | World, level and environment | `editor_ready` | No | No | — |
| `xg.world_level_and_environment.get_actor_count` | World, level and environment | `editor_ready` | No | No | — |
| `xg.world_level_and_environment.set_world_gravity` | World, level and environment | `editor_ready` | No | No | — |
| `xg.world_level_and_environment.get_world_gravity` | World, level and environment | `editor_ready` | No | No | — |
| `xg.world_level_and_environment.set_fog_density` | World, level and environment | `editor_ready` | No | No | — |
| `xg.world_level_and_environment.set_wind_direction` | World, level and environment | `editor_ready` | No | No | — |
| `xg.world_level_and_environment.set_wind_strength` | World, level and environment | `editor_ready` | No | No | — |
| `xg.world_level_and_environment.set_weather_state` | World, level and environment | `editor_ready` | No | No | — |
| `xg.world_level_and_environment.set_time_of_day` | World, level and environment | `editor_ready` | No | No | — |
| `xg.world_level_and_environment.get_time_of_day` | World, level and environment | `editor_ready` | No | No | — |
| `xg.water_bodies_and_buoyancy.find_water_body` | Water bodies and buoyancy | `verified` | Yes | Yes | — |
| `xg.water_bodies_and_buoyancy.sample_water_height` | Water bodies and buoyancy | `verified` | Yes | Yes | — |
| `xg.water_bodies_and_buoyancy.sample_water_normal` | Water bodies and buoyancy | `verified` | Yes | Yes | — |
| `xg.water_bodies_and_buoyancy.sample_water_flow` | Water bodies and buoyancy | `verified` | Yes | Yes | — |
| `xg.water_bodies_and_buoyancy.is_underwater` | Water bodies and buoyancy | `verified` | Yes | Yes | — |
| `xg.water_bodies_and_buoyancy.set_water_level` | Water bodies and buoyancy | `verified` | Yes | Yes | — |
| `xg.water_bodies_and_buoyancy.set_water_flow_speed` | Water bodies and buoyancy | `verified` | Yes | Yes | — |
| `xg.water_bodies_and_buoyancy.set_wave_intensity` | Water bodies and buoyancy | `verified` | Yes | Yes | — |
| `xg.water_bodies_and_buoyancy.add_water_disturbance` | Water bodies and buoyancy | `verified` | Yes | Yes | — |
| `xg.water_bodies_and_buoyancy.apply_buoyancy` | Water bodies and buoyancy | `verified` | Yes | Yes | — |
| `xg.water_bodies_and_buoyancy.set_underwater_post_process` | Water bodies and buoyancy | `verified` | Yes | Yes | — |
| `xg.landscape_mesh_terrain_and_foliage.sample_terrain_height` | Landscape, mesh terrain and foliage | `editor_ready` | No | No | — |
| `xg.landscape_mesh_terrain_and_foliage.sample_terrain_normal` | Landscape, mesh terrain and foliage | `editor_ready` | No | No | — |
| `xg.landscape_mesh_terrain_and_foliage.sample_terrain_layer` | Landscape, mesh terrain and foliage | `editor_ready` | No | No | — |
| `xg.landscape_mesh_terrain_and_foliage.paint_terrain_layer` | Landscape, mesh terrain and foliage | `editor_ready` | No | No | — |
| `xg.landscape_mesh_terrain_and_foliage.sculpt_terrain` | Landscape, mesh terrain and foliage | `editor_ready` | No | No | — |
| `xg.landscape_mesh_terrain_and_foliage.smooth_terrain` | Landscape, mesh terrain and foliage | `editor_ready` | No | No | — |
| `xg.landscape_mesh_terrain_and_foliage.erode_terrain` | Landscape, mesh terrain and foliage | `editor_ready` | No | No | — |
| `xg.landscape_mesh_terrain_and_foliage.sample_mesh_terrain` | Landscape, mesh terrain and foliage | `editor_ready` | No | No | — |
| `xg.landscape_mesh_terrain_and_foliage.set_landscape_material` | Landscape, mesh terrain and foliage | `editor_ready` | No | No | — |
| `xg.landscape_mesh_terrain_and_foliage.spawn_foliage` | Landscape, mesh terrain and foliage | `editor_ready` | No | No | — |
| `xg.landscape_mesh_terrain_and_foliage.remove_foliage` | Landscape, mesh terrain and foliage | `editor_ready` | No | No | — |
| `xg.landscape_mesh_terrain_and_foliage.update_asset_blend_mask` | Landscape, mesh terrain and foliage | `editor_ready` | No | No | — |
| `xg.procedural_generation_biomes_and_splines.generate_procedural_region` | Procedural generation, biomes and splines | `api_pending` | No | No | LumaProceduralGen |
| `xg.procedural_generation_biomes_and_splines.cancel_procedural_region` | Procedural generation, biomes and splines | `api_pending` | No | No | LumaProceduralGen |
| `xg.procedural_generation_biomes_and_splines.get_generation_seed` | Procedural generation, biomes and splines | `api_pending` | No | No | LumaProceduralGen |
| `xg.procedural_generation_biomes_and_splines.set_biome_weight` | Procedural generation, biomes and splines | `api_pending` | No | No | LumaProceduralGen |
| `xg.procedural_generation_biomes_and_splines.sample_biome` | Procedural generation, biomes and splines | `api_pending` | No | No | LumaProceduralGen |
| `xg.procedural_generation_biomes_and_splines.scatter_instances` | Procedural generation, biomes and splines | `api_pending` | No | No | LumaProceduralGen |
| `xg.procedural_generation_biomes_and_splines.poisson_disk_points` | Procedural generation, biomes and splines | `api_pending` | No | No | LumaProceduralGen |
| `xg.procedural_generation_biomes_and_splines.generate_spline` | Procedural generation, biomes and splines | `api_pending` | No | No | LumaProceduralGen |
| `xg.procedural_generation_biomes_and_splines.sample_spline` | Procedural generation, biomes and splines | `api_pending` | No | No | LumaProceduralGen |
| `xg.procedural_generation_biomes_and_splines.stamp_terrain` | Procedural generation, biomes and splines | `api_pending` | No | No | LumaProceduralGen |
| `xg.procedural_generation_biomes_and_splines.generate_dungeon_layout` | Procedural generation, biomes and splines | `api_pending` | No | No | LumaProceduralGen |
| `xg.cinematics_and_sequence_playback.play_sequence` | Cinematics and sequence playback | `api_pending` | No | No | LumaSequencer |
| `xg.cinematics_and_sequence_playback.pause_sequence` | Cinematics and sequence playback | `api_pending` | No | No | LumaSequencer |
| `xg.cinematics_and_sequence_playback.stop_sequence` | Cinematics and sequence playback | `api_pending` | No | No | LumaSequencer |
| `xg.cinematics_and_sequence_playback.seek_sequence` | Cinematics and sequence playback | `api_pending` | No | No | LumaSequencer |
| `xg.cinematics_and_sequence_playback.set_sequence_rate` | Cinematics and sequence playback | `api_pending` | No | No | LumaSequencer |
| `xg.cinematics_and_sequence_playback.bind_sequence_actor` | Cinematics and sequence playback | `api_pending` | No | No | LumaSequencer |
| `xg.cinematics_and_sequence_playback.trigger_camera_cut` | Cinematics and sequence playback | `api_pending` | No | No | LumaSequencer |
| `xg.cinematics_and_sequence_playback.play_camera_rail` | Cinematics and sequence playback | `api_pending` | No | No | LumaSequencer |
| `xg.cinematics_and_sequence_playback.add_timeline_marker` | Cinematics and sequence playback | `api_pending` | No | No | LumaSequencer |
| `xg.debug_logs_and_graph_profiler.print_string` | Debug, logs and graph profiler | `verified` | Yes | Yes | — |
| `xg.debug_logs_and_graph_profiler.print_value` | Debug, logs and graph profiler | `runtime_bound` | Yes | No | — |
| `xg.debug_logs_and_graph_profiler.draw_debug_line` | Debug, logs and graph profiler | `editor_ready` | No | No | — |
| `xg.debug_logs_and_graph_profiler.draw_debug_sphere` | Debug, logs and graph profiler | `editor_ready` | No | No | — |
| `xg.debug_logs_and_graph_profiler.draw_debug_box` | Debug, logs and graph profiler | `editor_ready` | No | No | — |
| `xg.debug_logs_and_graph_profiler.draw_debug_text` | Debug, logs and graph profiler | `editor_ready` | No | No | — |
| `xg.debug_logs_and_graph_profiler.log_warning` | Debug, logs and graph profiler | `runtime_bound` | Yes | No | — |
| `xg.debug_logs_and_graph_profiler.log_error` | Debug, logs and graph profiler | `runtime_bound` | Yes | No | — |
| `xg.debug_logs_and_graph_profiler.assert` | Debug, logs and graph profiler | `runtime_bound` | Yes | No | — |
| `xg.debug_logs_and_graph_profiler.ensure` | Debug, logs and graph profiler | `runtime_bound` | Yes | No | — |
| `xg.debug_logs_and_graph_profiler.trace_event` | Debug, logs and graph profiler | `editor_ready` | No | No | — |
| `xg.debug_logs_and_graph_profiler.begin_profile_scope` | Debug, logs and graph profiler | `editor_ready` | No | No | — |
| `xg.debug_logs_and_graph_profiler.end_profile_scope` | Debug, logs and graph profiler | `editor_ready` | No | No | — |
| `xg.debug_logs_and_graph_profiler.get_frame_time` | Debug, logs and graph profiler | `runtime_bound` | Yes | No | — |
| `xg.debug_logs_and_graph_profiler.get_actor_debug_name` | Debug, logs and graph profiler | `runtime_bound` | Yes | No | — |
| `xg.editor_utility_automation.editor_utility_entry` | Editor utility automation | `editor_ready` | No | No | — |
| `xg.editor_utility_automation.get_selected_actors` | Editor utility automation | `editor_ready` | No | No | — |
| `xg.editor_utility_automation.set_selected_actors` | Editor utility automation | `editor_ready` | No | No | — |
| `xg.editor_utility_automation.begin_undo_transaction` | Editor utility automation | `editor_ready` | No | No | — |
| `xg.editor_utility_automation.end_undo_transaction` | Editor utility automation | `editor_ready` | No | No | — |
| `xg.editor_utility_automation.create_asset` | Editor utility automation | `editor_ready` | No | No | — |
| `xg.editor_utility_automation.rename_asset` | Editor utility automation | `editor_ready` | No | No | — |
| `xg.editor_utility_automation.import_asset` | Editor utility automation | `editor_ready` | No | No | — |
| `xg.editor_utility_automation.save_dirty_assets` | Editor utility automation | `editor_ready` | No | No | — |
| `xg.editor_utility_automation.rebuild_navigation` | Editor utility automation | `editor_ready` | No | No | — |
| `xg.editor_utility_automation.rebuild_landscape` | Editor utility automation | `editor_ready` | No | No | — |
| `xg.editor_utility_automation.validate_asset` | Editor utility automation | `editor_ready` | No | No | — |
| `xg.editor_utility_automation.run_automated_test` | Editor utility automation | `editor_ready` | No | No | — |
| `xg.c_lua_and_python_api_bridges.call_native_function` | C++, Lua and Python API bridges | `api_pending` | No | No | LumaScriptingBridge |
| `xg.c_lua_and_python_api_bridges.call_lua_function` | C++, Lua and Python API bridges | `api_pending` | No | No | LumaScriptingBridge |
| `xg.c_lua_and_python_api_bridges.call_python_editor_tool` | C++, Lua and Python API bridges | `api_pending` | No | No | LumaScriptingBridge |
| `xg.c_lua_and_python_api_bridges.get_script_component` | C++, Lua and Python API bridges | `api_pending` | No | No | LumaScriptingBridge |
| `xg.c_lua_and_python_api_bridges.send_script_message` | C++, Lua and Python API bridges | `api_pending` | No | No | LumaScriptingBridge |
| `xg.c_lua_and_python_api_bridges.register_callback` | C++, Lua and Python API bridges | `api_pending` | No | No | LumaScriptingBridge |
| `xg.c_lua_and_python_api_bridges.unregister_callback` | C++, Lua and Python API bridges | `api_pending` | No | No | LumaScriptingBridge |
| `xg.advanced_state_and_concurrency.logic_state_machine` | Advanced state and concurrency | `editor_ready` | No | No | — |
| `xg.advanced_state_and_concurrency.enter_state` | Advanced state and concurrency | `editor_ready` | No | No | — |
| `xg.advanced_state_and_concurrency.exit_state` | Advanced state and concurrency | `editor_ready` | No | No | — |
| `xg.advanced_state_and_concurrency.transition_rule` | Advanced state and concurrency | `editor_ready` | No | No | — |
| `xg.advanced_state_and_concurrency.read_atomic` | Advanced state and concurrency | `editor_ready` | No | No | — |
| `xg.advanced_state_and_concurrency.write_atomic` | Advanced state and concurrency | `editor_ready` | No | No | — |
| `xg.advanced_state_and_concurrency.compare_exchange` | Advanced state and concurrency | `editor_ready` | No | No | — |
| `xg.advanced_state_and_concurrency.dispatch_main_thread` | Advanced state and concurrency | `runtime_bound` | Yes | No | — |
| `xg.advanced_state_and_concurrency.dispatch_worker_thread` | Advanced state and concurrency | `editor_ready` | No | No | — |
| `xg.advanced_state_and_concurrency.async_result_switch` | Advanced state and concurrency | `runtime_bound` | Yes | No | — |
| `xg.advanced_state_and_concurrency.make_result` | Advanced state and concurrency | `runtime_bound` | Yes | No | — |
| `xg.advanced_state_and_concurrency.unwrap_result` | Advanced state and concurrency | `runtime_bound` | Yes | No | — |