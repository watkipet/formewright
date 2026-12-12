<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform"
  xmlns:fo="http://www.w3.org/1999/XSL/Format">
  <xsl:include href="fixed-svg.xsl"/>
  <xsl:output method="xml" indent="no"/>
  <xsl:template match="/">
    <fo:root>
      <fo:layout-master-set>
        <xsl:for-each select="publication/layout/page">
          <fo:simple-page-master master-name="{@id}" page-width="{@width}pt" page-height="{@height}pt">
            <fo:region-body/>
          </fo:simple-page-master>
        </xsl:for-each>
      </fo:layout-master-set>
      <xsl:for-each select="publication/layout/page">
        <fo:page-sequence master-reference="{@id}" force-page-count="no-force">
          <fo:flow flow-name="xsl-region-body">
            <fo:block font-size="0pt" line-height="0pt" line-stacking-strategy="max-height">
              <fo:instream-foreign-object>
                <xsl:apply-templates select="." mode="fixed-svg"/>
              </fo:instream-foreign-object>
            </fo:block>
          </fo:flow>
        </fo:page-sequence>
      </xsl:for-each>
    </fo:root>
  </xsl:template>
</xsl:stylesheet>
