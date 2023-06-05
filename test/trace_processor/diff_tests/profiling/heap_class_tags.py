#!/usr/bin/env python3
# Copyright (C) 2022 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

from os import sys, path

import synth_common

HEAP_DUMP_SUPERCLASS_FIELD_NAME = "java.lang.Class.superClass"


class HeapGraphBuilder(object):

  def __init__(self, pid, heap_graph):
    self.heap_graph = heap_graph
    self.heap_graph.pid = pid
    self.objects = heap_graph.objects
    self.field_names = heap_graph.field_names

    self.interned_types = {}
    self.interned_field_names = {}
    # class type id -> class object
    self.class_objects = {}
    self.superclass_field_name_iid = self.add_field_name(
        HEAP_DUMP_SUPERCLASS_FIELD_NAME)
    location_name = self.heap_graph.location_names.add()
    location_name.iid = 1
    location_name.str = "test.apk".encode('utf-8')
    self.heap_graph.continued = False
    self.heap_graph.index = 0

  def _intern(self, intern_map, value):
    if value in intern_map:
      return intern_map[value]
    next_id = len(intern_map) + 1
    intern_map[value] = next_id
    return next_id

  def _intern_type(self, value):
    return self._intern(self.interned_types, value)

  def _intern_field_name(self, value):
    return self._intern(self.interned_field_names, value)

  def _add_class_object(self, type_id):
    if type_id in self.class_objects:
      return self.class_objects[type_id]
    class_object = self.add_unlinked_object(type_id)
    self.class_objects[type_id] = class_object
    return class_object

  def _java_lang_class(self, name):
    return "java.lang.Class<" + name + ">"

  def add_unlinked_object(self, type_id, size=0):
    obj_id = len(self.objects) + 1
    new_object = self.objects.add()
    new_object.id = obj_id
    new_object.type_id = type_id
    if size > 0:
      new_object.self_size = size
    return new_object

  def add_unlinked_type(self, name, size=0):
    new_type = self.heap_graph.types.add()
    new_type.class_name = name
    new_type.id = self._intern_type(name)
    new_type.object_size = size
    new_type.location_id = 1
    return new_type

  def add_type(self, name, superclass=None, size=0, field_names=[]):
    new_type = self.add_unlinked_type(name, size)
    if superclass is not None:
      sc_class_type = self.add_unlinked_type(
          self._java_lang_class(superclass.class_name))
      sc_class_object = self._add_class_object(sc_class_type.id)

      this_class_type = self.add_unlinked_type(self._java_lang_class(name))
      this_class_object = self._add_class_object(this_class_type.id)

      this_class_object.reference_field_id.append(
          self.superclass_field_name_iid)
      this_class_object.reference_object_id.append(sc_class_object.id)

    for field_name in field_names:
      new_type.reference_field_id.append(self.add_field_name(field_name))
    return new_type

  def add_object(self, object_type, size=0, referenced_objects=[]):
    new_object = self.add_unlinked_object(object_type.id, size)
    for ref_object in referenced_objects:
      new_object.reference_object_id.append(ref_object.id)
    return new_object

  def add_root(self, root_type, objects=[]):
    root = self.heap_graph.roots.add()
    root.root_type = root_type
    for obj in objects:
      root.object_ids.append(obj.id)
    return root

  def add_field_name(self, field_name_str):
    field_name_id = self._intern_field_name(field_name_str)
    field_name = self.field_names.add()
    field_name.iid = field_name_id
    field_name.str = field_name_str.encode('utf-8')
    return field_name_id


trace = synth_common.create_trace()
trace.add_packet()
trace.add_process(1, 0, 'init')
trace.add_process(pid=2, ppid=1, cmdline='system_server')

hbuilder = HeapGraphBuilder(pid=2, heap_graph=trace.add_heap_graph(ts=10))

activity = hbuilder.add_type("android.app.Activity")
activity_child = hbuilder.add_type("ChildOfActivity", activity)
activity_grandchild = hbuilder.add_type("GrandchildOfActivity", activity_child)
activity_object = hbuilder.add_object(activity_grandchild)

binder = hbuilder.add_type("android.os.Binder")
binder_child = hbuilder.add_type("ChildOfBinder", binder)
binder_object = hbuilder.add_object(binder_child)

weak_ref = hbuilder.add_type("java.lang.ref.WeakReference")
weak_ref_object = hbuilder.add_object(weak_ref)

binder_proxy = hbuilder.add_type("android.os.BinderProxy")
bp_object = hbuilder.add_object(binder_proxy)

# we consider bp_owner_1 as a binder proxy
bp_owner_1 = hbuilder.add_type(
    name="aa.SomeListener$Stub$Proxy", field_names=["bp_field"])
bp_owner_1_obj_1 = hbuilder.add_object(
    object_type=bp_owner_1, size=1024, referenced_objects=[bp_object])
bp_owner_1_obj_2 = hbuilder.add_object(object_type=bp_owner_1)

# bp_owner_2 is NOT a binder proxy, but just happens to reference a bp_object
bp_owner_2 = hbuilder.add_type(
    name="IHappenToOwnABinderProxy", field_names=["bp_field"])
bp_owner_2_obj = hbuilder.add_object(
    object_type=bp_owner_2, size=2048, referenced_objects=[bp_object])

# ROOT_JNI_GLOBAL
jni_global_root = hbuilder.add_root(1, [binder_object, weak_ref_object])

trace_out = trace.trace.SerializeToString()
sys.stdout.buffer.write(trace_out)
