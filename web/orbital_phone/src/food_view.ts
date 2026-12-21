// The food view as the phone reports it to the player's side: the food by id (B5, Arena Authority)

import type { Point } from "./orbital_phone_module.ts";

export interface FoodView {
  readonly food: readonly { readonly id: number; readonly position: Point }[];
}

/**
 * @brief The position of the food a view gives an id, as the terminal's controls look it up (orbital_controls)
 *
 * @return Nothing for an id not in the view
 */
export function positionOf(view: FoodView, foodId: number): Point | undefined {
  return view.food.find((food) => food.id === foodId)?.position;
}
