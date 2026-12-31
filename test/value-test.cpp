#include <gtest/gtest.h>

import chunk;
import object;
import opcode;
import value;
import vm;
import std;

TEST(Value, BooleanAndNil) {
  for (bool input : {false, true}) {
    const Value value {bool_val(input)};
    EXPECT_TRUE(is_bool(value));
    EXPECT_FALSE(is_nil(value));
    EXPECT_FALSE(is_char(value));
    EXPECT_FALSE(is_number(value));
    EXPECT_FALSE(is_obj(value));
    EXPECT_EQ(as_bool(value), input);
    EXPECT_EQ(value_to_string(value), input ? "true" : "false");
  }

  const Value value {nil_val()};
  EXPECT_TRUE(is_nil(value));
  EXPECT_FALSE(is_bool(value));
  EXPECT_FALSE(is_char(value));
  EXPECT_FALSE(is_number(value));
  EXPECT_FALSE(is_obj(value));
  EXPECT_EQ(value_to_string(value), "nil");
}

TEST(Value, NumberRoundTrip) {
  for (double input : {
         0.0,
         -0.0,
         1.5,
         -42.25,
         std::numeric_limits<double>::min(),
         std::numeric_limits<double>::denorm_min(),
         std::numeric_limits<double>::max(),
         std::numeric_limits<double>::infinity(),
         -std::numeric_limits<double>::infinity(),
         std::numeric_limits<double>::quiet_NaN()
       }) {
    const Value value {number_val(input)};
    EXPECT_TRUE(is_number(value));
    EXPECT_FALSE(is_bool(value));
    EXPECT_FALSE(is_char(value));
    EXPECT_FALSE(is_nil(value));
    EXPECT_FALSE(is_obj(value));
    EXPECT_EQ(std::bit_cast<Value>(as_number(value)), std::bit_cast<Value>(input));
  }
}

TEST(Value, NumberFormatting) {
  EXPECT_EQ(value_to_string(number_val(42.25)), "42.25");
  EXPECT_EQ(value_to_string(number_val(-0.0)), "-0");
  EXPECT_EQ(value_to_string(number_val(std::numeric_limits<double>::infinity())), "infinity");
  EXPECT_EQ(value_to_string(number_val(-std::numeric_limits<double>::infinity())), "-infinity");
  EXPECT_EQ(value_to_string(number_val(std::numeric_limits<double>::quiet_NaN())), "NaN");
}

TEST(Value, ObjectPointerRoundTrip) {
  const auto object {new_string("hello")};
  const Value value {obj_val(object.get())};
  EXPECT_TRUE(is_obj(value));
  EXPECT_FALSE(is_bool(value));
  EXPECT_FALSE(is_char(value));
  EXPECT_FALSE(is_nil(value));
  EXPECT_FALSE(is_number(value));
  EXPECT_EQ(as_obj(value), object.get());
  EXPECT_EQ(value_to_string(value), "hello");
}

TEST(Value, FunctionObjectFormatting) {
  const auto object {new_function(Chunk {"example"})};
  EXPECT_EQ(as_obj(obj_val(object.get())), object.get());
  EXPECT_EQ(value_to_string(obj_val(object.get())), "<fn example>");
}

TEST(Value, CharacterRoundTrip) {
  for (int byte = 0; byte <= 255; ++byte) {
    const char character {std::bit_cast<char>(static_cast<unsigned char>(byte))};
    const Value value {char_val(character)};
    EXPECT_TRUE(is_char(value));
    EXPECT_FALSE(is_bool(value));
    EXPECT_FALSE(is_nil(value));
    EXPECT_FALSE(is_number(value));
    EXPECT_FALSE(is_obj(value));
    EXPECT_EQ(as_char(value), character);
    EXPECT_EQ(value_to_string(value), std::string(1, character));
  }
}

TEST(Value, CharacterDoesNotMatchOtherTypes) {
  EXPECT_FALSE(is_char(nil_val()));
  EXPECT_FALSE(is_char(bool_val(false)));
  EXPECT_FALSE(is_char(bool_val(true)));
  EXPECT_FALSE(is_char(number_val(1.0)));
  const auto object {new_string("test")};
  EXPECT_FALSE(is_char(obj_val(object.get())));
}

TEST(Value, CharacterConstantPrintsInVm) {
  Chunk chunk {"test"};
  chunk.add_constant(char_val('x'));
  chunk.write(OP_CONSTANT);
  chunk.write(0);
  chunk.write(OP_PRINT);
  VirtualMachine vm;
  testing::internal::CaptureStdout();
  EXPECT_TRUE(vm.run(std::move(chunk)));
  EXPECT_EQ(testing::internal::GetCapturedStdout(), "x\n");
}

TEST(Value, VmResultIsPopped) {
  VirtualMachine vm;
  EXPECT_FALSE(vm.pop_result().has_value());

  Chunk chunk {"test"};
  chunk.write(OP_TRUE);
  EXPECT_TRUE(vm.run(std::move(chunk)));
  const auto result {vm.pop_result()};
  ASSERT_TRUE(result.has_value());
  EXPECT_EQ(value_to_string(*result), "true");
  EXPECT_FALSE(vm.pop_result().has_value());

  Chunk empty {"empty"};
  EXPECT_TRUE(vm.run(std::move(empty)));
  EXPECT_FALSE(vm.pop_result().has_value());
}
