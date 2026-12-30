// SPDX-License-Identifier: GPL-3.0-only
package dev.lumen.skins.adapter;
import java.util.Map;
import net.minecraftforge.fml.relauncher.IFMLLoadingPlugin;

@IFMLLoadingPlugin.MCVersion("1.12.2")
@IFMLLoadingPlugin.Name("Lumen local skins (fallback)")
@IFMLLoadingPlugin.TransformerExclusions({"dev.lumen.skins."})
public final class CorePlugin implements IFMLLoadingPlugin {
    @Override public String[] getASMTransformerClass(){return new String[]{"dev.lumen.skins.adapter.CoreTransformer"};}
    @Override public String getModContainerClass(){return null;}
    @Override public String getSetupClass(){return null;}
    @Override public void injectData(Map<String,Object> data){ }
    @Override public String getAccessTransformerClass(){return null;}
}
